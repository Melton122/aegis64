#include <arch/x86_64/io.h>
#include <kernel/pci.h>
#include <kernel/printk.h>
#include <mm/slab.h>
#include <lib/string.h>

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA    0xCFC

static int pci_match(struct device *dev, struct driver *drv)
{
    struct pci_device *pdev = (struct pci_device *)dev;
    struct pci_driver *pdrv = (struct pci_driver *)drv;
    
    if (pdrv->vendor_id != 0xFFFF && pdrv->vendor_id != pdev->vendor_id) return 0;
    if (pdrv->device_id != 0xFFFF && pdrv->device_id != pdev->device_id) return 0;
    if (pdrv->class_code != 0xFF && pdrv->class_code != pdev->class_code) return 0;
    if (pdrv->subclass != 0xFF && pdrv->subclass != pdev->subclass) return 0;
    
    return 1;
}

struct bus pci_bus = {
    .name = "pci",
    .match = pci_match,
    .devices = LIST_HEAD_INIT(pci_bus.devices),
    .drivers = LIST_HEAD_INIT(pci_bus.drivers),
};

void pci_bus_init(void)
{
    bus_register(&pci_bus);
}

uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset)
{
    uint32_t address = (uint32_t)((((uint32_t)bus) << 16) | (((uint32_t)slot) << 11) | (((uint32_t)func) << 8) | (offset & 0xfc) | 0x80000000);
    outl(PCI_CONFIG_ADDRESS, address);
    return inl(PCI_CONFIG_DATA);
}

void pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val)
{
    uint32_t address = (uint32_t)((((uint32_t)bus) << 16) | (((uint32_t)slot) << 11) | (((uint32_t)func) << 8) | (offset & 0xfc) | 0x80000000);
    outl(PCI_CONFIG_ADDRESS, address);
    outl(PCI_CONFIG_DATA, val);
}

void pci_write16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint16_t val)
{
    uint32_t old = pci_read32(bus, slot, func, offset);
    uint32_t mask = 0xFFFF << ((offset & 2) * 8);
    uint32_t new_val = (old & ~mask) | ((uint32_t)val << ((offset & 2) * 8));
    pci_write32(bus, slot, func, offset, new_val);
}

void pci_write8(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint8_t val)
{
    uint32_t old = pci_read32(bus, slot, func, offset);
    uint32_t mask = 0xFF << ((offset & 3) * 8);
    uint32_t new_val = (old & ~mask) | ((uint32_t)val << ((offset & 3) * 8));
    pci_write32(bus, slot, func, offset, new_val);
}

uint16_t pci_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset)
{
    uint32_t val = pci_read32(bus, slot, func, offset);
    return (uint16_t)((val >> ((offset & 2) * 8)) & 0xffff);
}

uint8_t pci_read8(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset)
{
    uint32_t val = pci_read32(bus, slot, func, offset);
    return (uint8_t)((val >> ((offset & 3) * 8)) & 0xff);
}

static void pci_check_function(uint8_t bus, uint8_t device, uint8_t function)
{
    uint16_t vendor_id = pci_read16(bus, device, function, PCI_VENDOR_ID);
    if (vendor_id == 0xFFFF) return;

    struct pci_device *pdev = kmalloc(sizeof(struct pci_device));
    memset(pdev, 0, sizeof(*pdev));
    
    pdev->bus_nr = bus;
    pdev->slot = device;
    pdev->function = function;
    pdev->vendor_id = vendor_id;
    pdev->device_id = pci_read16(bus, device, function, PCI_DEVICE_ID);
    pdev->class_code = pci_read8(bus, device, function, PCI_CLASS);
    pdev->subclass = pci_read8(bus, device, function, PCI_SUBCLASS);
    pdev->prog_if = pci_read8(bus, device, function, PCI_PROG_IF);
    pdev->irq = pci_read8(bus, device, function, 0x3C);

    ksprintf(pdev->dev.name, "pci:%02x:%02x.%d", bus, device, function);
    pdev->dev.bus = &pci_bus;

    printk("pci: found %s [0x%04x:0x%04x] class %02x subclass %02x\n",
           pdev->dev.name, pdev->vendor_id, pdev->device_id, pdev->class_code, pdev->subclass);

    device_register(&pdev->dev);
}

void pci_init(void)
{
    pci_bus_init();
    printk("pci: enumerating devices...\n");
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t device = 0; device < 32; device++) {
            uint16_t vendor_id = pci_read16((uint8_t)bus, device, 0, PCI_VENDOR_ID);
            if (vendor_id != 0xFFFF) {
                pci_check_function((uint8_t)bus, device, 0);
                uint8_t header_type = pci_read8((uint8_t)bus, device, 0, PCI_HEADER_TYPE);
                if ((header_type & 0x80) != 0) {
                    for (uint8_t function = 1; function < 8; function++) {
                        if (pci_read16((uint8_t)bus, device, function, PCI_VENDOR_ID) != 0xFFFF) {
                            pci_check_function((uint8_t)bus, device, function);
                        }
                    }
                }
            }
        }
    }
}
