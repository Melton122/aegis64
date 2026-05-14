#include <drivers/usb/usb.h>
#include <kernel/pci.h>
#include <kernel/printk.h>
#include <mm/slab.h>
#include <arch/x86_64/io.h>
#include <lib/string.h>

#define UHCI_REG_USBCMD    0x00
#define UHCI_REG_USBSTS    0x02
#define UHCI_REG_USBINTR   0x04
#define UHCI_REG_FRNUM     0x06
#define UHCI_REG_FRBASEADD 0x08
#define UHCI_REG_SOFMOD    0x0C
#define UHCI_REG_PORTSC1   0x10
#define UHCI_REG_PORTSC2   0x12

struct uhci_priv {
    uint16_t io_base;
};

static int uhci_probe(struct device *dev)
{
    struct pci_device *pci_dev = (struct pci_device *)dev;
    uint32_t bar0 = pci_read32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, PCI_BAR0);
    if (!(bar0 & 1)) return -1; /* Must be I/O */
    
    uint16_t io_base = bar0 & 0xFFFE;
    printk("uhci: found controller at %s, io_base=0x%x\n", pci_dev->dev.name, io_base);
    
    struct uhci_priv *priv = kmalloc(sizeof(struct uhci_priv));
    priv->io_base = io_base;
    
    /* Reset controller */
    outw(io_base + UHCI_REG_USBCMD, 0x0002);
    for (int i = 0; i < 1000; i++) {
        if (!(inw(io_base + UHCI_REG_USBCMD) & 0x0002)) break;
    }
    
    printk("uhci: controller reset complete\n");
    
    return 0;
}

static struct pci_driver uhci_driver = {
    .drv = {
        .name = "uhci",
        .probe = uhci_probe,
    },
    .vendor_id = 0xFFFF,
    .device_id = 0xFFFF,
    .class_code = 0x0C,
    .subclass = 0x03,
};

void usb_init(void)
{
    extern struct bus pci_bus;
    uhci_driver.drv.bus = &pci_bus;
    driver_register(&uhci_driver.drv);
    printk("usb: uhci driver registered\n");
}

void uhci_init(void)
{
    printk("uhci: host controller driver ready\n");
}
