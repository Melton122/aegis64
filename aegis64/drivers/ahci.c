#include <drivers/ahci.h>
#include <kernel/block.h>
#include <kernel/layout.h>
#include <kernel/panic.h>
#include <kernel/pci.h>
#include <kernel/printk.h>
#include <lib/string.h>
#include <mm/pmm.h>
#include <mm/slab.h>
#include <mm/vmm.h>
#include <sched/thread.h>

#define SATA_SIG_ATA    0x00000101
#define SATA_SIG_ATAPI  0xEB140101
#define SATA_SIG_SEMB   0xC33C0101
#define SATA_SIG_PM     0x96690101

#define HBA_PORT_DET_PRESENT 3
#define HBA_PORT_IPM_ACTIVE  1

struct hba_port {
    uint32_t clb;       /* Command list base address, 1K-byte aligned */
    uint32_t clbu;      /* Command list base address upper 32 bits */
    uint32_t fb;        /* FIS base address, 256-byte aligned */
    uint32_t fbu;       /* FIS base address upper 32 bits */
    uint32_t is;        /* Interrupt status */
    uint32_t ie;        /* Interrupt enable */
    uint32_t cmd;       /* Command and status */
    uint32_t rsv0;
    uint32_t tfd;       /* Task file data */
    uint32_t sig;       /* Signature */
    uint32_t ssts;      /* SATA status (SCR0:SStatus) */
    uint32_t sctl;      /* SATA control (SCR2:SControl) */
    uint32_t serr;      /* SATA error (SCR1:SError) */
    uint32_t sact;      /* SATA active (SCR3:SActive) */
    uint32_t ci;        /* Command issue */
    uint32_t sntf;      /* SATA notification (SCR4:SNotification) */
    uint32_t fbs;       /* FIS-based switch control */
    uint32_t rsv1[11];
    uint32_t vendor[4];
};

struct hba_mem {
    uint32_t cap;       /* Host capability */
    uint32_t ghc;       /* Global host control */
    uint32_t is;        /* Interrupt status */
    uint32_t pi;        /* Ports implemented */
    uint32_t vs;        /* Version */
    uint32_t ccc_ctl;   /* Command completion coalescing control */
    uint32_t ccc_pts;   /* Command completion coalescing ports */
    uint32_t em_loc;    /* Enclosure management location */
    uint32_t em_ctl;    /* Enclosure management control */
    uint32_t cap2;      /* Host capabilities extended */
    uint32_t bohc;      /* BIOS/OS handoff control and status */
    uint8_t  rsv[0x74];
    uint8_t  vendor[0x60];
    struct hba_port ports[32];
};

struct hba_cmd_header {
    uint8_t  cfl:5;     /* Command FIS length in DWORDS */
    uint8_t  a:1;       /* ATAPI */
    uint8_t  w:1;       /* Write */
    uint8_t  p:1;       /* Prefetchable */
    uint8_t  r:1;       /* Reset */
    uint8_t  b:1;       /* BIST */
    uint8_t  c:1;       /* Clear busy upon R_OK */
    uint8_t  rsv0:1;
    uint8_t  pmp:4;     /* Port multiplier port */
    uint16_t prdtl;     /* Physical region descriptor table length */
    uint32_t prdbc;     /* Physical region descriptor byte count transferred */
    uint32_t ctba;      /* Command table descriptor base address */
    uint32_t ctbau;     /* Command table descriptor base address upper 32 bits */
    uint32_t rsv1[4];
};

struct hba_prdt_entry {
    uint32_t dba;       /* Data base address */
    uint32_t dbau;      /* Data base address upper 32 bits */
    uint32_t rsv0;
    uint32_t dbc:22;    /* Data byte count, 0-based */
    uint32_t rsv1:9;
    uint32_t i:1;       /* Interrupt on completion */
};

struct hba_cmd_tbl {
    uint8_t  cfis[64];  /* Command FIS */
    uint8_t  acmd[16];  /* ATAPI command */
    uint8_t  rsv[48];
    struct hba_prdt_entry prdt_entry[1]; /* Physical region descriptor table entries, up to 65535 */
};

struct fis_reg_h2d {
    uint8_t  fis_type;  /* FIS_TYPE_REG_H2D */
    uint8_t  pmport:4;
    uint8_t  rsv0:3;
    uint8_t  c:1;       /* 1: Command, 0: Control */
    uint8_t  command;   /* Command register */
    uint8_t  featurel;  /* Feature register, 7:0 */
    uint8_t  lba0;      /* LBA low register, 7:0 */
    uint8_t  lba1;      /* LBA mid register, 15:8 */
    uint8_t  lba2;      /* LBA high register, 23:16 */
    uint8_t  device;    /* Device register */
    uint8_t  lba3;      /* LBA register, 31:24 */
    uint8_t  lba4;      /* LBA register, 39:32 */
    uint8_t  lba5;      /* LBA register, 47:40 */
    uint8_t  featureh;  /* Feature register, 15:8 */
    uint8_t  countl;    /* Count register, 7:0 */
    uint8_t  counth;    /* Count register, 15:8 */
    uint8_t  icc;       /* Isochronous command completion */
    uint8_t  control;   /* Control register */
    uint8_t  rsv1[4];
};

struct ahci_drive {
    struct block_device blk;
    struct hba_port *port;
};

#define ATA_CMD_READ_DMA_EX     0x25
#define ATA_CMD_WRITE_DMA_EX    0x35
#define ATA_CMD_IDENTIFY        0xEC

static void port_stop(struct hba_port *port)
{
    port->cmd &= ~1; /* Clear ST */
    port->cmd &= ~(1 << 4); /* Clear FRE */
    while (port->cmd & (1 << 15) || port->cmd & (1 << 14)) {
        thread_yield();
    }
}

static void port_start(struct hba_port *port)
{
    while (port->cmd & (1 << 15)) {
        thread_yield();
    }
    port->cmd |= (1 << 4); /* Set FRE */
    port->cmd |= 1;        /* Set ST */
}

static int ahci_io(struct ahci_drive *drive, uint64_t lba, uint32_t count, void *buf, int write)
{
    struct hba_port *port = drive->port;
    
    port->is = (uint32_t)-1; /* Clear pending interrupts */
    
    int slot = 0; /* Use slot 0 for simplicity */
    struct hba_cmd_header *cmd_header = (struct hba_cmd_header *)(PHYS_DIRECT_MAP_BASE + port->clb);
    cmd_header += slot;
    
    cmd_header->cfl = sizeof(struct fis_reg_h2d) / sizeof(uint32_t);
    cmd_header->w = write ? 1 : 0;
    cmd_header->prdtl = 1; /* One PRDT entry */
    
    struct hba_cmd_tbl *cmd_tbl = (struct hba_cmd_tbl *)(PHYS_DIRECT_MAP_BASE + cmd_header->ctba);
    memset(cmd_tbl, 0, sizeof(*cmd_tbl) + sizeof(struct hba_prdt_entry));
    
    /* Setup PRDT */
    uint64_t phys_buf = virt_to_phys((uintptr_t)buf); /* Assuming buf is linearly mapped */
    cmd_tbl->prdt_entry[0].dba = (uint32_t)phys_buf;
    cmd_tbl->prdt_entry[0].dbau = (uint32_t)(phys_buf >> 32);
    cmd_tbl->prdt_entry[0].dbc = (count * 512) - 1; /* byte count - 1 */
    cmd_tbl->prdt_entry[0].i = 1;
    
    /* Setup FIS */
    struct fis_reg_h2d *cmdfis = (struct fis_reg_h2d *)(&cmd_tbl->cfis);
    cmdfis->fis_type = 0x27; /* FIS_TYPE_REG_H2D */
    cmdfis->c = 1; /* Command */
    cmdfis->command = write ? ATA_CMD_WRITE_DMA_EX : ATA_CMD_READ_DMA_EX;
    
    cmdfis->lba0 = (uint8_t)lba;
    cmdfis->lba1 = (uint8_t)(lba >> 8);
    cmdfis->lba2 = (uint8_t)(lba >> 16);
    cmdfis->device = 1 << 6; /* LBA mode */
    
    cmdfis->lba3 = (uint8_t)(lba >> 24);
    cmdfis->lba4 = (uint8_t)(lba >> 32);
    cmdfis->lba5 = (uint8_t)(lba >> 40);
    
    cmdfis->countl = count & 0xFF;
    cmdfis->counth = (count >> 8) & 0xFF;
    
    /* Wait until port is not busy */
    while ((port->tfd & (0x80 | 0x08))) {
        thread_yield();
    }
    
    /* Issue command */
    port->ci = 1 << slot;
    
    /* Wait for completion */
    while (port->ci & (1 << slot)) {
        if (port->is & (1 << 30)) { /* Task File Error */
            printk("ahci: task file error\n");
            return -1;
        }
        thread_yield();
    }
    
    if (port->is & (1 << 30)) {
        printk("ahci: task file error after completion\n");
        return -1;
    }
    
    return 0;
}

static int ahci_read(struct block_device *dev, uint64_t lba, uint32_t count, void *buf)
{
    struct ahci_drive *drive = dev->priv;
    return ahci_io(drive, lba, count, buf, 0);
}

static int ahci_write(struct block_device *dev, uint64_t lba, uint32_t count, const void *buf)
{
    struct ahci_drive *drive = dev->priv;
    /* We cast buf to void* because ahci_io expects it, but we won't modify it on write */
    return ahci_io(drive, lba, count, (void *)buf, 1);
}

static void ahci_probe_port(volatile struct hba_mem *mem, int port_no)
{
    struct hba_port *port = (struct hba_port *)&mem->ports[port_no];
    
    uint32_t ssts = port->ssts;
    uint8_t ipm = (ssts >> 8) & 0x0F;
    uint8_t det = ssts & 0x0F;
    
    if (det != HBA_PORT_DET_PRESENT || ipm != HBA_PORT_IPM_ACTIVE)
        return;
        
    if (port->sig != SATA_SIG_ATA) {
        printk("ahci: port %d is not a SATA disk (sig=%x)\n", port_no, port->sig);
        return;
    }
    
    printk("ahci: port %d is a SATA disk\n", port_no);
    
    port_stop(port);
    
    void *phys = pmm_alloc_page();
    if (!phys) {
        printk("ahci: OOM allocating port buffers\n");
        return;
    }
    
    void *virt = (void *)phys_to_virt((uintptr_t)phys);
    memset(virt, 0, PAGE_SIZE);
    
    port->clb = (uint32_t)(uintptr_t)phys;
    port->clbu = 0;
    
    port->fb = (uint32_t)(uintptr_t)phys + 1024;
    port->fbu = 0;
    
    struct hba_cmd_header *cmdheader = (struct hba_cmd_header *)virt;
    cmdheader[0].ctba = (uint32_t)(uintptr_t)phys + 1024 + 256;
    cmdheader[0].ctbau = 0;
    
    port_start(port);
    
    /* Register block device */
    struct ahci_drive *drive = kmalloc(sizeof(*drive));
    if (!drive) {
        printk("ahci: OOM allocating drive struct\n");
        return;
    }
    
    memset(drive, 0, sizeof(*drive));
    drive->port = port;

    char name[8];
    strcpy(name, "ahci0");
    name[4] += port_no;

    strcpy(drive->blk.name, name);
    drive->blk.block_size = 512;
    drive->blk.priv = drive;
    drive->blk.read_blocks = ahci_read;
    drive->blk.write_blocks = ahci_write;

    /* Send IDENTIFY DEVICE to get actual disk size */
    uint8_t identify_buf[512];
    memset(identify_buf, 0, sizeof(identify_buf));
    int id_ret = ahci_io(drive, 0, 1, identify_buf, 0);
    if (id_ret == 0) {
        /* Words 60-61: total addressable sectors (28-bit LBA) */
        uint32_t lba_lo = *(uint16_t *)(identify_buf + 120);
        uint32_t lba_hi = *(uint16_t *)(identify_buf + 122);
        drive->blk.total_blocks = ((uint64_t)lba_hi << 16) | lba_lo;
        printk("ahci: %s capacity=%lu sectors\n", name, drive->blk.total_blocks);
    } else {
        drive->blk.total_blocks = 0;
        printk("ahci: %s IDENTIFY failed, capacity unknown\n", name);
    }

    block_register(&drive->blk);
}

static int ahci_probe(struct device *dev)
{
    struct pci_device *pci_dev = (struct pci_device *)dev;
    printk("ahci: initializing controller at %s\n", pci_dev->dev.name);
    
    uint32_t bar5 = pci_read32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, PCI_BAR5);
    uintptr_t abar = bar5 & 0xFFFFFFF0;
    
    volatile struct hba_mem *mem = (volatile struct hba_mem *)phys_to_virt(abar);
    mem->ghc |= (1 << 31); /* AE */
    mem->ghc |= (1 << 1);  /* IE */
    
    uint32_t pi = mem->pi;
    for (int i = 0; i < 32; i++) {
        if (pi & (1 << i)) {
            ahci_probe_port(mem, i);
        }
    }
    return 0;
}

static struct pci_driver ahci_driver = {
    .drv = {
        .name = "ahci",
        .probe = ahci_probe,
    },
    .vendor_id = 0xFFFF,
    .device_id = 0xFFFF,
    .class_code = 0x01,
    .subclass = 0x06,
};

void ahci_init(void)
{
    extern struct bus pci_bus;
    ahci_driver.drv.bus = &pci_bus;
    driver_register(&ahci_driver.drv);
}
