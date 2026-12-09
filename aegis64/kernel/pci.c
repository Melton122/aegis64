#include <arch/x86_64/io.h>
#include <kernel/pci.h>
#include <kernel/printk.h>
#include <mm/slab.h>
#include <lib/string.h>

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA    0xCFC

/* Common PCI vendor names */
static const struct { uint16_t id; const char *name; } pci_vendors[] = {
    { 0x8086, "Intel" },
    { 0x10DE, "NVIDIA" },
    { 0x1002, "AMD/ATI" },
    { 0x10EC, "Realtek" },
    { 0x1102, "Creative" },
    { 0x1B21, "ASMedia" },
    { 0x1B4B, "Marvell" },
    { 0x1969, "Atheros" },
    { 0x14E4, "Broadcom" },
    { 0x1133, "Chelsio" },
    { 0x1AF4, "Red Hat/VirtIO" },
    { 0x1234, "QEMU" },
    { 0, NULL }
};

/* Common PCI class names */
static const struct { uint8_t class; uint8_t subclass; const char *name; } pci_classes[] = {
    { 0x00, 0x00, "Legacy Device" },
    { 0x00, 0x01, "VGA-Compatible Device" },
    { 0x01, 0x00, "SCSI Controller" },
    { 0x01, 0x06, "SATA Controller (AHCI)" },
    { 0x01, 0x08, "NVMe Controller" },
    { 0x01, 0x80, "Other Mass Storage" },
    { 0x02, 0x00, "Ethernet Controller" },
    { 0x03, 0x00, "VGA Controller" },
    { 0x04, 0x01, "Audio Device" },
    { 0x04, 0x03, "HD Audio Controller" },
    { 0x06, 0x00, "Host Bridge" },
    { 0x06, 0x01, "ISA Bridge" },
    { 0x06, 0x04, "PCI-to-PCI Bridge" },
    { 0x0C, 0x03, "USB Controller (UHCI)" },
    { 0x0C, 0x03, "USB Controller (EHCI)" },
    { 0xFF, 0xFF, NULL }
};

static const char *pci_vendor_name(uint16_t id)
{
    for (int i = 0; pci_vendors[i].name; i++)
        if (pci_vendors[i].id == id) return pci_vendors[i].name;
    return "Unknown";
}

static const char *pci_class_name(uint8_t class, uint8_t subclass)
{
    for (int i = 0; pci_classes[i].name; i++)
        if (pci_classes[i].class == class && pci_classes[i].subclass == subclass)
            return pci_classes[i].name;
    return "Unknown";
}

/* Detect BAR size by writing all 1s and reading back */
static uint32_t pci_bar_size(uint8_t bus, uint8_t slot, uint8_t func, uint8_t bar_off)
{
    uint32_t original = pci_read32(bus, slot, func, bar_off);
    pci_write32(bus, slot, func, bar_off, 0xFFFFFFFF);
    uint32_t size = pci_read32(bus, slot, func, bar_off);
    pci_write32(bus, slot, func, bar_off, original);

    if (size == 0) return 0;

    if (original & 1) {
        /* I/O port BAR */
        return ~(size & 0xFFFFFFFC) + 1;
    } else {
        /* Memory BAR */
        return ~(size & 0xFFFFFFF0) + 1;
    }
}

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

    /* Detect BAR sizes */
    uint32_t bar0_size = pci_bar_size(bus, device, function, PCI_BAR0);
    uint32_t bar1_size = pci_bar_size(bus, device, function, PCI_BAR1);
    uint32_t bar5_size = pci_bar_size(bus, device, function, PCI_BAR5);

    printk("pci: %s [%04x:%04x] %s %s rev=%d IRQ=%d BAR0=%uKB BAR5=%uKB\n",
           pdev->dev.name, pdev->vendor_id, pdev->device_id,
           pci_vendor_name(vendor_id),
           pci_class_name(pdev->class_code, pdev->subclass),
           pdev->prog_if, pdev->irq,
           bar0_size / 1024, bar5_size / 1024);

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
