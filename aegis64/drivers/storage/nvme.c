#include <kernel/pci.h>
#include <kernel/block.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <mm/pmm.h>
#include <mm/slab.h>
#include <mm/vmm.h>
#include <arch/x86_64/paging.h>
#include <lib/string.h>

/* NVMe register offsets (BAR0) */
#define NVME_REG_CAP      0x0000  /* Controller Capabilities */
#define NVME_REG_VS       0x0008  /* Version */
#define NVME_REG_INTMS    0x000C  /* Interrupt Mask Set */
#define NVME_REG_INTMC    0x0010  /* Interrupt Mask Clear */
#define NVME_REG_CC       0x0014  /* Controller Configuration */
#define NVME_REG_CSTS     0x001C  /* Controller Status */
#define NVME_REG_AQA      0x0024  /* Admin Queue Attributes */
#define NVME_REG_ASQ      0x0028  /* Admin Submission Queue Base Address */
#define NVME_REG_ACQ      0x0030  /* Admin Completion Queue Base Address */

/* CC register bits */
#define NVME_CC_ENABLE    (1 << 0)
#define NVME_CC_CSS_NVM   (0 << 4)
#define NVME_CC_MPS_SHIFT 7
#define NVME_CC_AMSQ_SHIFT 16
#define NVME_CC_IOCQES_SHIFT 20

/* CSTS register bits */
#define NVME_CSTS_RDY     (1 << 0)
#define NVME_CSTS_CFS     (1 << 1)

/* Submission queue entry opcodes */
#define NVME_CMD_IDENTIFY 0x06
#define NVME_CMD_CREATE_IO_CQ 0x05
#define NVME_CMD_CREATE_IO_SQ 0x01
#define NVME_CMD_READ     0x02
#define NVME_CMD_WRITE    0x01

/* Admin commands */
#define NVME_ADMIN_IDENTIFY_CNS_NS 0x00
#define NVME_ADMIN_IDENTIFY_CNS_CTRL 0x01

struct nvme_sq_entry {
    uint8_t  opcode;
    uint8_t  flags;
    uint16_t cid;
    uint32_t nsid;
    uint64_t rsvd[2];
    uint16_t mptr_lo;
    uint16_t mptr_hi;
    uint16_t prp1_lo;
    uint16_t prp1_hi;
    uint64_t prp2;
    uint16_t cdw10;
    uint16_t cdw11;
    uint16_t cdw12;
    uint16_t cdw13;
    uint16_t cdw14;
    uint16_t cdw15;
} __attribute__((packed));

struct nvme_cq_entry {
    uint32_t dw0;
    uint32_t rsvd;
    uint16_t sq_head;
    uint16_t sq_id;
    uint16_t cid;
    uint16_t status;
} __attribute__((packed));

struct nvme_ns_info {
    uint64_t size_blocks;
    uint32_t block_size;
};

struct nvme_controller {
    struct device dev;
    uintptr_t bar0_virt;
    uint16_t io_base;
    uint32_t page_size;

    /* Admin queues */
    volatile struct nvme_sq_entry *admin_sq;
    volatile struct nvme_cq_entry *admin_cq;
    uint32_t admin_sq_tail;
    uint32_t admin_cq_head;

    /* I/O queues */
    volatile struct nvme_sq_entry *io_sq;
    volatile struct nvme_cq_entry *io_cq;
    uint32_t io_sq_tail;
    uint32_t io_cq_head;
    uint16_t io_sqid;
    uint16_t io_cqid;

    /* Namespace info */
    uint32_t ns_count;
    struct nvme_ns_info ns[16];

    /* Block device registration */
    struct block_device blk;

    spinlock_t lock;
};

static inline uint32_t nvme_read32(struct nvme_controller *ctrl, uint32_t off)
{
    return *(volatile uint32_t *)(ctrl->bar0_virt + off);
}

static inline void nvme_write32(struct nvme_controller *ctrl, uint32_t off, uint32_t val)
{
    *(volatile uint32_t *)(ctrl->bar0_virt + off) = val;
}

static inline uint64_t nvme_read64(struct nvme_controller *ctrl, uint32_t off)
{
    return *(volatile uint64_t *)(ctrl->bar0_virt + off);
}

static inline void nvme_write64(struct nvme_controller *ctrl, uint32_t off, uint64_t val)
{
    *(volatile uint64_t *)(ctrl->bar0_virt + off) = val;
}

/* Wait for admin completion */
static int nvme_wait_admin(struct nvme_controller *ctrl, uint16_t cid)
{
    for (int i = 0; i < 100000; i++) {
        volatile struct nvme_cq_entry *cqe = &ctrl->admin_cq[ctrl->admin_cq_head];
        if (cqe->status & 0x1) { /* P=1 (phase bit flipped) */
            if (cqe->cid == cid) {
                uint16_t status = (cqe->status >> 1) & 0x7FFF;
                /* Advance CQ head */
                ctrl->admin_cq_head = (ctrl->admin_cq_head + 1) % 2;
                /* Update CQ tail doorbell */
                nvme_write32(ctrl, NVME_REG_ACQ + 0, ctrl->admin_cq_head);
                return status == 0 ? 0 : -1;
            }
        }
        __asm__ volatile ("pause");
    }
    return -1;
}

/* Submit an admin command */
static int nvme_submit_admin(struct nvme_controller *ctrl, volatile struct nvme_sq_entry *cmd)
{
    uint16_t cid = ctrl->admin_sq_tail;
    cmd->cid = cid;

    volatile struct nvme_sq_entry *dst = &ctrl->admin_sq[ctrl->admin_sq_tail];
    memcpy((void *)dst, (const void *)cmd, sizeof(*cmd));

    ctrl->admin_sq_tail = (ctrl->admin_sq_tail + 1) % 2;
    /* Ring submission doorbell */
    nvme_write32(ctrl, NVME_REG_ASQ + 0, ctrl->admin_sq_tail);

    return nvme_wait_admin(ctrl, cid);
}

/* Create I/O completion queue (32 entries) */
static int nvme_create_io_cq(struct nvme_controller *ctrl)
{
    volatile struct nvme_sq_entry cmd = {0};
    cmd.opcode = NVME_CMD_CREATE_IO_CQ;
    uint64_t cq_phys = virt_to_phys((uintptr_t)ctrl->io_cq);
    cmd.prp1_lo = cq_phys & 0xFFFF;
    cmd.prp1_hi = (cq_phys >> 16) >> 16;
    cmd.cdw10 = (32 - 1) | (0 << 16); /* Queue size 32, physically contiguous */
    cmd.cdw11 = (1 << 0); /* Interrupts enabled */
    ctrl->io_cqid = 1;
    cmd.nsid = ctrl->io_cqid;

    return nvme_submit_admin(ctrl, &cmd);
}

/* Create I/O submission queue (32 entries) */
static int nvme_create_io_sq(struct nvme_controller *ctrl)
{
    volatile struct nvme_sq_entry cmd = {0};
    cmd.opcode = NVME_CMD_CREATE_IO_SQ;
    uint64_t sq_phys = virt_to_phys((uintptr_t)ctrl->io_sq);
    cmd.prp1_lo = sq_phys & 0xFFFF;
    cmd.prp1_hi = (sq_phys >> 16) >> 16;
    cmd.cdw10 = (32 - 1) | (0 << 16);
    cmd.cdw11 = (1 << 0) | (ctrl->io_cqid << 16); /* Physically contiguous, CQ identifier */
    cmd.nsid = 1;
    ctrl->io_sqid = 1;

    return nvme_submit_admin(ctrl, &cmd);
}

/* Identify namespace */
static int nvme_identify_ns(struct nvme_controller *ctrl, uint32_t nsid, struct nvme_ns_info *info)
{
    void *buf_phys = pmm_alloc_page();
    if (!buf_phys) return -1;
    memset((void *)phys_to_virt((uintptr_t)buf_phys), 0, PAGE_SIZE);

    volatile struct nvme_sq_entry cmd = {0};
    cmd.opcode = NVME_CMD_IDENTIFY;
    cmd.nsid = nsid;
    uint64_t buf_va = (uint64_t)phys_to_virt((uintptr_t)buf_phys);
    cmd.prp1_lo = buf_va & 0xFFFF;
    cmd.prp1_hi = (buf_va >> 16) >> 16;
    cmd.cdw10 = NVME_ADMIN_IDENTIFY_CNS_NS;

    int ret = nvme_submit_admin(ctrl, &cmd);
    if (ret == 0) {
        uint8_t *data = (uint8_t *)phys_to_virt((uintptr_t)buf_phys);
        uint64_t nsze = *(uint64_t *)(data + 0);
        uint32_t lba_fmt = *(uint32_t *)(data + 128);
        uint32_t lba_size = 1 << (lba_fmt & 0xFF);
        info->size_blocks = nsze;
        info->block_size = lba_size;
    }

    pmm_free_page(buf_phys);
    return ret;
}

/* I/O read */
static int nvme_io_read(struct block_device *dev, uint64_t lba, uint32_t count, void *buf)
{
    struct nvme_controller *ctrl = (struct nvme_controller *)dev->priv;
    spinlock_acquire(&ctrl->lock);

    void *buf_phys = pmm_alloc_page();
    if (!buf_phys) { spinlock_release(&ctrl->lock); return -1; }

    volatile struct nvme_sq_entry cmd = {0};
    cmd.opcode = NVME_CMD_READ;
    cmd.nsid = 1;
    uint64_t buf_va = (uint64_t)phys_to_virt((uintptr_t)buf_phys);
    cmd.prp1_lo = buf_va & 0xFFFF;
    cmd.prp1_hi = (buf_va >> 16) >> 16;
    cmd.cdw10 = (uint32_t)(lba & 0xFFFFFFFF);
    cmd.cdw11 = (uint32_t)(lba >> 32);
    cmd.cdw12 = count - 1;

    uint16_t cid = ctrl->io_sq_tail;
    cmd.cid = cid;
    volatile struct nvme_sq_entry *dst = &ctrl->io_sq[ctrl->io_sq_tail];
    memcpy((void *)dst, (const void *)&cmd, sizeof(cmd));
    ctrl->io_sq_tail = (ctrl->io_sq_tail + 1) % 32;
    nvme_write32(ctrl, NVME_REG_ASQ + (ctrl->io_sqid - 1) * 0x1000 + 0, ctrl->io_sq_tail);

    /* Poll for completion */
    int ret = -1;
    for (int i = 0; i < 100000; i++) {
        volatile struct nvme_cq_entry *cqe = &ctrl->io_cq[ctrl->io_cq_head];
        if (cqe->status & 0x1) {
            ctrl->io_cq_head = (ctrl->io_cq_head + 1) % 32;
            nvme_write32(ctrl, NVME_REG_ACQ + (ctrl->io_cqid - 1) * 0x1000 + 4, ctrl->io_cq_head);
            uint16_t status = (cqe->status >> 1) & 0x7FFF;
            if (status == 0) {
                memcpy(buf, (void *)phys_to_virt((uintptr_t)buf_phys), 512 * count);
                ret = 0;
            }
            break;
        }
        __asm__ volatile ("pause");
    }

    pmm_free_page(buf_phys);
    spinlock_release(&ctrl->lock);
    return ret;
}

/* I/O write */
static int nvme_io_write(struct block_device *dev, uint64_t lba, uint32_t count, const void *buf)
{
    struct nvme_controller *ctrl = (struct nvme_controller *)dev->priv;
    spinlock_acquire(&ctrl->lock);

    void *buf_phys = pmm_alloc_page();
    if (!buf_phys) { spinlock_release(&ctrl->lock); return -1; }
    memcpy((void *)phys_to_virt((uintptr_t)buf_phys), buf, 512 * count);

    volatile struct nvme_sq_entry cmd = {0};
    cmd.opcode = NVME_CMD_WRITE;
    cmd.nsid = 1;
    uint64_t buf_va = (uint64_t)phys_to_virt((uintptr_t)buf_phys);
    cmd.prp1_lo = buf_va & 0xFFFF;
    cmd.prp1_hi = (buf_va >> 16) >> 16;
    cmd.cdw10 = (uint32_t)(lba & 0xFFFFFFFF);
    cmd.cdw11 = (uint32_t)(lba >> 32);
    cmd.cdw12 = count - 1;

    uint16_t cid = ctrl->io_sq_tail;
    cmd.cid = cid;
    volatile struct nvme_sq_entry *dst = &ctrl->io_sq[ctrl->io_sq_tail];
    memcpy((void *)dst, (const void *)&cmd, sizeof(cmd));
    ctrl->io_sq_tail = (ctrl->io_sq_tail + 1) % 32;
    nvme_write32(ctrl, NVME_REG_ASQ + (ctrl->io_sqid - 1) * 0x1000 + 0, ctrl->io_sq_tail);

    int ret = -1;
    for (int i = 0; i < 100000; i++) {
        volatile struct nvme_cq_entry *cqe = &ctrl->io_cq[ctrl->io_cq_head];
        if (cqe->status & 0x1) {
            ctrl->io_cq_head = (ctrl->io_cq_head + 1) % 32;
            nvme_write32(ctrl, NVME_REG_ACQ + (ctrl->io_cqid - 1) * 0x1000 + 4, ctrl->io_cq_head);
            uint16_t status = (cqe->status >> 1) & 0x7FFF;
            ret = (status == 0) ? 0 : -1;
            break;
        }
        __asm__ volatile ("pause");
    }

    pmm_free_page(buf_phys);
    spinlock_release(&ctrl->lock);
    return ret;
}

static int nvme_probe(struct device *dev)
{
    struct pci_device *pci_dev = (struct pci_device *)dev;
    uint32_t bar0 = pci_read32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, PCI_BAR0);
    uintptr_t phys_addr = bar0 & 0xFFFFFFF0;

    printk("nvme: found controller at %s, mmio=0x%p\n", pci_dev->dev.name, (void *)phys_addr);

    struct nvme_controller *ctrl = kmalloc(sizeof(struct nvme_controller));
    if (!ctrl) return -1;
    memset(ctrl, 0, sizeof(*ctrl));
    spinlock_init(&ctrl->lock);
    ctrl->bar0_virt = phys_to_virt(phys_addr);

    /* Enable bus mastering */
    uint32_t cmd = pci_read32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, 0x04);
    pci_write32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, 0x04, cmd | 0x04);

    /* Disable controller first */
    nvme_write32(ctrl, NVME_REG_CC, nvme_read32(ctrl, NVME_REG_CC) & ~NVME_CC_ENABLE);
    for (int i = 0; i < 10000; i++) {
        if (!(nvme_read32(ctrl, NVME_REG_CSTS) & NVME_CSTS_RDY)) break;
    }

    /* Allocate admin queues (1 entry each for simplicity) */
    void *sq_phys = pmm_alloc_page();
    void *cq_phys = pmm_alloc_page();
    if (!sq_phys || !cq_phys) return -1;

    ctrl->admin_sq = (volatile struct nvme_sq_entry *)phys_to_virt((uintptr_t)sq_phys);
    ctrl->admin_cq = (volatile struct nvme_cq_entry *)phys_to_virt((uintptr_t)cq_phys);
    memset((void *)ctrl->admin_sq, 0, PAGE_SIZE);
    memset((void *)ctrl->admin_cq, 0, PAGE_SIZE);

    /* Set admin queue attributes */
    nvme_write32(ctrl, NVME_REG_AQA, (0 << 16) | 0); /* 1 entry each */

    /* Set admin queue addresses */
    nvme_write64(ctrl, NVME_REG_ASQ, (uint64_t)(uintptr_t)sq_phys);
    nvme_write64(ctrl, NVME_REG_ACQ, (uint64_t)(uintptr_t)cq_phys);

    /* Enable controller */
    uint32_t cc = NVME_CC_ENABLE | NVME_CC_CSS_NVM | (0 << NVME_CC_MPS_SHIFT) |
                  (0 << NVME_CC_AMSQ_SHIFT) | (0 << NVME_CC_IOCQES_SHIFT);
    nvme_write32(ctrl, NVME_REG_CC, cc);

    /* Wait for RDY */
    for (int i = 0; i < 100000; i++) {
        if (nvme_read32(ctrl, NVME_REG_CSTS) & NVME_CSTS_RDY) break;
    }

    if (!(nvme_read32(ctrl, NVME_REG_CSTS) & NVME_CSTS_RDY)) {
        printk("nvme: controller failed to become ready\n");
        return -1;
    }

    printk("nvme: controller enabled\n");

    /* Allocate I/O queues */
    void *io_sq_phys = pmm_alloc_page();
    void *io_cq_phys = pmm_alloc_page();
    if (!io_sq_phys || !io_cq_phys) return -1;

    ctrl->io_sq = (volatile struct nvme_sq_entry *)phys_to_virt((uintptr_t)io_sq_phys);
    ctrl->io_cq = (volatile struct nvme_cq_entry *)phys_to_virt((uintptr_t)io_cq_phys);
    memset((void *)ctrl->io_sq, 0, PAGE_SIZE);
    memset((void *)ctrl->io_cq, 0, PAGE_SIZE);

    if (nvme_create_io_cq(ctrl) < 0) {
        printk("nvme: failed to create I/O completion queue\n");
        return -1;
    }
    if (nvme_create_io_sq(ctrl) < 0) {
        printk("nvme: failed to create I/O submission queue\n");
        return -1;
    }

    /* Identify namespace 1 */
    struct nvme_ns_info info;
    if (nvme_identify_ns(ctrl, 1, &info) == 0) {
        printk("nvme: namespace 1: %lu blocks x %u bytes\n", info.size_blocks, info.block_size);
        ctrl->ns[0] = info;
        ctrl->ns_count = 1;

        /* Register as block device */
        snprintf(ctrl->blk.name, sizeof(ctrl->blk.name), "nvme0n1");
        ctrl->blk.block_size = info.block_size;
        ctrl->blk.total_blocks = info.size_blocks;
        ctrl->blk.read_blocks = nvme_io_read;
        ctrl->blk.write_blocks = nvme_io_write;
        ctrl->blk.priv = ctrl;
        block_register(&ctrl->blk);
    } else {
        printk("nvme: no namespaces found\n");
    }

    return 0;
}

static struct pci_driver nvme_driver = {
    .drv = {
        .name = "nvme",
        .probe = nvme_probe,
    },
    .vendor_id = 0xFFFF,
    .device_id = 0xFFFF,
    .class_code = 0x01,
    .subclass = 0x08,
};

void nvme_init(void)
{
    extern struct bus pci_bus;
    nvme_driver.drv.bus = &pci_bus;
    driver_register(&nvme_driver.drv);
}
