#include <arch/x86_64/gdt.h>
#include <arch/x86_64/tss.h>
#include <kernel/printk.h>
#include <kernel/types.h>

struct gdt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static uint64_t gdt[7];
static struct gdt_ptr gdt_desc;

static void set_tss_descriptor(uint16_t selector, uint64_t base, uint32_t limit)
{
    uint32_t index = selector >> 3;

    gdt[index] =
        ((uint64_t)(limit & 0xFFFF)) |
        ((base & 0xFFFFFFULL) << 16) |
        (0x89ULL << 40) |
        (((uint64_t)(limit >> 16) & 0xFULL) << 48) |
        (((base >> 24) & 0xFFULL) << 56);
    gdt[index + 1] = base >> 32;
}

void gdt_init(void)
{
    struct tss_entry *tss = tss_get_bsp();
    uint16_t tss_selector = GDT_TSS;

    gdt[0] = 0;
    gdt[1] = 0x00AF9A000000FFFFULL;  /* kernel code: DPL 0 */
    gdt[2] = 0x00AF92000000FFFFULL;  /* kernel data: DPL 0 */
    gdt[3] = 0x00AFF2000000FFFFULL;  /* user data:   DPL 3 */
    gdt[4] = 0x00AFFA000000FFFFULL;  /* user code:   DPL 3 */
    set_tss_descriptor(GDT_TSS, (uint64_t)(uintptr_t)tss, sizeof(*tss) - 1);

    gdt_desc.limit = sizeof(gdt) - 1;
    gdt_desc.base = (uint64_t)(uintptr_t)gdt;

    __asm__ volatile ("lgdt %0" : : "m"(gdt_desc) : "memory");
    __asm__ volatile (
        "pushq %[code]\n"
        "leaq 1f(%%rip), %%rax\n"
        "pushq %%rax\n"
        "lretq\n"
        "1:\n"
        "mov %[data], %%ax\n"
        "mov %%ax, %%ds\n"
        "mov %%ax, %%es\n"
        "mov %%ax, %%ss\n"
        "ltr %w[tss]\n"
        :
        : [code] "i"(GDT_KERNEL_CODE),
          [data] "i"(GDT_KERNEL_DATA),
          [tss] "r"(tss_selector)
        : "rax", "memory");

    printk("gdt: loaded with bsp tss=%p\n", tss);
}
