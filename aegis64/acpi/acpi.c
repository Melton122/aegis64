#include <acpi/acpi.h>
#include <kernel/layout.h>
#include <kernel/multiboot2.h>
#include <kernel/panic.h>
#include <kernel/printk.h>
#include <lib/string.h>
#include <arch/x86_64/io.h>

/* ─── Multiboot2 ACPI tag ─── */
struct multiboot_tag_acpi {
    uint32_t type;
    uint32_t size;
    uint8_t rsdp[0];
} __attribute__((packed));

/* ─── ACPI 1.0 RSDP (20 bytes) ─── */
struct acpi_rsdp_v1 {
    char signature[8];
    uint8_t checksum;
    char oemid[6];
    uint8_t revision;
    uint32_t rsdt_address;
} __attribute__((packed));

/* ─── ACPI 2.0+ RSDP (36 bytes) ─── */
struct acpi_rsdp_v2 {
    char signature[8];
    uint8_t checksum;
    char oemid[6];
    uint8_t revision;
    uint32_t rsdt_address;
    uint32_t length;
    uint64_t xsdt_address;
    uint8_t extended_checksum;
    uint8_t reserved[3];
} __attribute__((packed));

/* ─── Generic SDT header ─── */
struct acpi_sdt_header {
    char signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char oemid[6];
    char oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} __attribute__((packed));

/* ─── FADT ─── */
struct acpi_fadt {
    struct acpi_sdt_header header;
    uint32_t firmware_ctrl;
    uint32_t dsdt;
    uint8_t  reserved;
    uint8_t  preferred_pm_profile;
    uint16_t sci_int;
    uint32_t smi_cmd;
    uint8_t  acpi_enable;
    uint8_t  acpi_disable;
    uint8_t  s4bios_req;
    uint8_t  pstate_cnt;
    uint32_t pm1a_evt_blk;
    uint32_t pm1b_evt_blk;
    uint32_t pm1a_cnt_blk;
    uint32_t pm1b_cnt_blk;
    uint32_t pm2_cnt_blk;
    uint32_t pm_tmr_blk;
    uint32_t gpe0_blk;
    uint32_t gpe1_blk;
    uint8_t  pm1_evt_len;
    uint8_t  pm1_cnt_len;
    uint8_t  pm2_cnt_len;
    uint8_t  pm_tmr_len;
    uint8_t  gpe0_len;
    uint8_t  gpe1_len;
    uint8_t  gpe1_base;
    uint8_t  cstate_cnt;
    uint16_t flush_size;
    uint16_t flush_stride;
    uint8_t  duty_offset;
    uint8_t  duty_width;
    uint8_t  day_alrm;
    uint8_t  mon_alrm;
    uint8_t  century;
    uint16_t boot_arch_flags;
    uint8_t  reserved2;
    uint32_t flags;
    uint8_t  reset_reg[12];
    uint8_t  reset_value;
} __attribute__((packed));

/* ─── MADT ─── */
struct acpi_madt {
    struct acpi_sdt_header header;
    uint32_t local_apic_address;
    uint32_t flags;
    uint8_t entries[];
} __attribute__((packed));

struct acpi_madt_entry_header {
    uint8_t type;
    uint8_t length;
} __attribute__((packed));

struct acpi_madt_local_apic {
    struct acpi_madt_entry_header header;
    uint8_t acpi_processor_id;
    uint8_t apic_id;
    uint32_t flags;
} __attribute__((packed));

struct acpi_madt_io_apic {
    struct acpi_madt_entry_header header;
    uint8_t io_apic_id;
    uint8_t reserved;
    uint32_t io_apic_address;
    uint32_t global_system_interrupt_base;
} __attribute__((packed));

struct acpi_madt_interrupt_override {
    struct acpi_madt_entry_header header;
    uint8_t bus;
    uint8_t source;
    uint32_t global_system_interrupt;
    uint16_t flags;
} __attribute__((packed));

/* ─── Module state ─── */
static uintptr_t local_apic_phys = 0;
static uintptr_t io_apic_phys = 0;
static struct acpi_fadt *fadt = NULL;

#define MAX_CPUS 32
static uint8_t apic_ids[MAX_CPUS];
static int num_cpus = 0;

/* ─── MADT parsing ─── */
static void parse_madt(struct acpi_madt *madt)
{
    if (!madt || madt->header.length < sizeof(struct acpi_madt)) {
        printk("acpi: invalid MADT, skipping\n");
        return;
    }

    printk("acpi: found MADT, local APIC at physical %p\n",
           (void *)(uintptr_t)madt->local_apic_address);
    local_apic_phys = madt->local_apic_address;

    uint8_t *ptr = madt->entries;
    uint8_t *end = (uint8_t *)madt + madt->header.length;

    while (ptr + sizeof(struct acpi_madt_entry_header) <= end) {
        struct acpi_madt_entry_header *entry = (struct acpi_madt_entry_header *)ptr;

        /* Validate entry length to prevent infinite loops or overruns */
        if (entry->length == 0 || ptr + entry->length > end) {
            printk("acpi: invalid MADT entry length %u, aborting parse\n", entry->length);
            break;
        }

        if (entry->type == MADT_TYPE_LOCAL_APIC) {
            if (ptr + sizeof(struct acpi_madt_local_apic) <= end) {
                struct acpi_madt_local_apic *lapic = (struct acpi_madt_local_apic *)ptr;
                /* Enabled (bit 0) or online capable (bit 1) */
                if ((lapic->flags & 0x1) || (lapic->flags & 0x2)) {
                    if (num_cpus < MAX_CPUS) {
                        apic_ids[num_cpus++] = lapic->apic_id;
                        printk("acpi: found Local APIC ID=%u\n", lapic->apic_id);
                    } else {
                        printk("acpi: too many CPUs, ignoring APIC ID=%u\n", lapic->apic_id);
                    }
                }
            }
        } else if (entry->type == MADT_TYPE_IO_APIC) {
            if (ptr + sizeof(struct acpi_madt_io_apic) <= end) {
                struct acpi_madt_io_apic *io = (struct acpi_madt_io_apic *)ptr;
                io_apic_phys = io->io_apic_address;
                printk("acpi: found I/O APIC ID=%u at %p\n",
                       io->io_apic_id, (void *)(uintptr_t)io->io_apic_address);
            }
        } else if (entry->type == MADT_TYPE_INTERRUPT_OVERRIDE) {
            if (ptr + sizeof(struct acpi_madt_interrupt_override) <= end) {
                struct acpi_madt_interrupt_override *iso =
                    (struct acpi_madt_interrupt_override *)ptr;
                printk("acpi: found ISO bus=%u source=%u gsi=%u\n",
                       iso->bus, iso->source, iso->global_system_interrupt);
            }
        }

        ptr += entry->length;
    }
}

/* ─── RSDT parsing ─── */
static void parse_rsdt(struct acpi_sdt_header *rsdt)
{
    if (!rsdt || memcmp(rsdt->signature, "RSDT", 4) != 0) {
        printk("acpi: invalid RSDT, skipping\n");
        return;
    }

    if (rsdt->length < sizeof(struct acpi_sdt_header)) {
        printk("acpi: RSDT too small\n");
        return;
    }

    int entries = (rsdt->length - sizeof(struct acpi_sdt_header)) / 4;
    uint32_t *tables = (uint32_t *)((uintptr_t)rsdt + sizeof(struct acpi_sdt_header));

    for (int i = 0; i < entries; i++) {
        struct acpi_sdt_header *header =
            (struct acpi_sdt_header *)(PHYS_DIRECT_MAP_BASE + tables[i]);

        if (memcmp(header->signature, "APIC", 4) == 0) {
            parse_madt((struct acpi_madt *)header);
        } else if (memcmp(header->signature, "FACP", 4) == 0) {
            if (header->length >= sizeof(struct acpi_fadt)) {
                fadt = (struct acpi_fadt *)header;
                printk("acpi: found FADT/FACP (size=%u)\n", header->length);
            } else {
                printk("acpi: FADT too small (%u bytes), ignoring\n", header->length);
            }
        }
    }
}

/* ─── XSDT parsing ─── */
static void parse_xsdt(struct acpi_sdt_header *xsdt)
{
    if (!xsdt || memcmp(xsdt->signature, "XSDT", 4) != 0) {
        printk("acpi: invalid XSDT, skipping\n");
        return;
    }

    if (xsdt->length < sizeof(struct acpi_sdt_header)) {
        printk("acpi: XSDT too small\n");
        return;
    }

    int entries = (xsdt->length - sizeof(struct acpi_sdt_header)) / 8;
    uint64_t *tables = (uint64_t *)((uintptr_t)xsdt + sizeof(struct acpi_sdt_header));

    for (int i = 0; i < entries; i++) {
        struct acpi_sdt_header *header =
            (struct acpi_sdt_header *)(PHYS_DIRECT_MAP_BASE + tables[i]);

        if (memcmp(header->signature, "APIC", 4) == 0) {
            parse_madt((struct acpi_madt *)header);
        } else if (memcmp(header->signature, "FACP", 4) == 0) {
            if (header->length >= sizeof(struct acpi_fadt)) {
                fadt = (struct acpi_fadt *)header;
                printk("acpi: found FADT/FACP (size=%u)\n", header->length);
            } else {
                printk("acpi: FADT too small (%u bytes), ignoring\n", header->length);
            }
        }
    }
}

/* ─── RSDP checksum validation ─── */
static int validate_rsdp_checksum(const void *rsdp, size_t len)
{
    const uint8_t *bytes = rsdp;
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) {
        sum += bytes[i];
    }
    return sum == 0;
}

/* ─── Main ACPI initialization ─── */
void acpi_init(uintptr_t multiboot_info)
{
    const struct multiboot_tag *tag;
    const struct multiboot_tag_acpi *acpi_tag = NULL;
    const struct acpi_rsdp_v2 *rsdp = NULL;

    tag = multiboot_find_tag(multiboot_info, MULTIBOOT_TAG_TYPE_ACPI_NEW);
    if (tag) {
        acpi_tag = (const struct multiboot_tag_acpi *)tag;
        rsdp = (const struct acpi_rsdp_v2 *)acpi_tag->rsdp;
        printk("acpi: found ACPI 2.0+ RSDP via multiboot2\n");
    } else {
        tag = multiboot_find_tag(multiboot_info, MULTIBOOT_TAG_TYPE_ACPI_OLD);
        if (tag) {
            acpi_tag = (const struct multiboot_tag_acpi *)tag;
            rsdp = (const struct acpi_rsdp_v2 *)acpi_tag->rsdp;
            printk("acpi: found ACPI 1.0 RSDP via multiboot2\n");
        }
    }

    if (!rsdp) {
        printk("acpi: no ACPI tag found in multiboot2 info\n");
        return;
    }

    if (memcmp(rsdp->signature, "RSD PTR ", 8) != 0) {
        panic("acpi: invalid RSDP signature");
    }

    /* Determine structure size based on revision */
    size_t rsdp_len = (rsdp->revision >= 2) ? sizeof(struct acpi_rsdp_v2)
                                              : sizeof(struct acpi_rsdp_v1);

    if (!validate_rsdp_checksum(rsdp, rsdp_len)) {
        printk("acpi: warning: RSDP checksum invalid\n");
        /* Continue anyway — many emulators have broken checksums */
    }

    /* Try XSDT first (ACPI 2.0+) */
    if (rsdp->revision >= 2 && rsdp->length >= sizeof(struct acpi_rsdp_v2)) {
        if (rsdp->xsdt_address != 0) {
            struct acpi_sdt_header *xsdt =
                (struct acpi_sdt_header *)(PHYS_DIRECT_MAP_BASE + rsdp->xsdt_address);
            parse_xsdt(xsdt);
            if (local_apic_phys != 0) {
                return; /* Success */
            }
        }
    }

    /* Fall back to RSDT */
    if (rsdp->rsdt_address != 0) {
        struct acpi_sdt_header *rsdt =
            (struct acpi_sdt_header *)(PHYS_DIRECT_MAP_BASE + rsdp->rsdt_address);
        parse_rsdt(rsdt);
        if (local_apic_phys != 0) {
            return; /* Success */
        }
    }

    printk("acpi: failed to find valid RSDT/XSDT\n");
}

/* ─── Getters ─── */
uintptr_t acpi_get_local_apic_phys(void)
{
    return local_apic_phys;
}

uintptr_t acpi_get_io_apic_phys(void)
{
    return io_apic_phys;
}

int acpi_get_apic_ids(uint8_t *out_ids, int max)
{
    if (!out_ids || max <= 0) {
        return 0;
    }
    int count = (num_cpus > max) ? max : num_cpus;
    for (int i = 0; i < count; i++) {
        out_ids[i] = apic_ids[i];
    }
    return count;
}

/* ─── Shutdown ─── */
void acpi_shutdown(void)
{
    if (!fadt) {
        printk("acpi: no FADT, cannot shutdown\n");
        return;
    }

    if (fadt->pm1a_cnt_blk == 0) {
        printk("acpi: no valid PM1a_CNT_BLK, cannot shutdown\n");
        return;
    }

    printk("acpi: attempting shutdown (S5)...\n");
    /* SLP_TYPa = 5 (S5), SLP_EN = 1 << 13 */
    uint16_t pm1a_cnt = (5 << 10) | (1 << 13);
    outw(fadt->pm1a_cnt_blk, pm1a_cnt);

    /* Spin — we should never reach here on real hardware */
    printk("acpi: shutdown command sent, halting\n");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

/* ─── Reboot ─── */
void acpi_reboot(void)
{
    if (!fadt) {
        printk("acpi: no FADT, falling back to keyboard reboot\n");
        goto fallback_reboot;
    }

    /* Check Reset Register Support flag (bit 10) */
    if (fadt->flags & (1 << 10)) {
        printk("acpi: attempting reboot via reset register...\n");
        /* Simplified — real hardware needs Generic Address Structure parsing */
        outb(0xCF9, 0x06); /* PCI reset */
        goto done;
    }

fallback_reboot:
    /* Triple fault fallback: load invalid IDT and trigger interrupt */
    printk("acpi: attempting triple-fault reboot...\n");
    __asm__ volatile (
        "lidt (%0)\n\t"
        "int $3\n\t"
        :
        : "r" (0)
        : "memory"
    );

done:
    for (;;) {
        __asm__ volatile ("hlt");
    }
}