#include <kernel/pci.h>
#include <kernel/printk.h>
#include <mm/slab.h>
#include <lib/string.h>

struct nvme_controller {
    struct device dev;
    uintptr_t bar0;
    /* NVMe registers */
};

static int nvme_probe(struct device *dev)
{
    struct pci_device *pci_dev = (struct pci_device *)dev;
    uint32_t bar0 = pci_read32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, PCI_BAR0);
    uint32_t bar1 = pci_read32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, PCI_BAR1);
    uintptr_t phys_addr = ((uintptr_t)bar1 << 32) | (bar0 & 0xFFFFFFF0);

    printk("nvme: found controller at %s, mmio=0x%p\n", pci_dev->dev.name, (void *)phys_addr);
    
    struct nvme_controller *ctrl = kmalloc(sizeof(struct nvme_controller));
    if (!ctrl) {
        printk("nvme: OOM allocating controller struct\n");
        return -1;
    }
    ctrl->bar0 = phys_addr;
    
    /* NVMe initialization would go here:
       1. Map BAR0
       2. Set Admin Queue addresses
       3. Enable controller
       4. Identify namespaces */
    
    printk("nvme: controller detected, pending initialization\n");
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
    .subclass = 0x08, /* NVM Express */
};

void nvme_init(void)
{
    extern struct bus pci_bus;
    nvme_driver.drv.bus = &pci_bus;
    driver_register(&nvme_driver.drv);
}
