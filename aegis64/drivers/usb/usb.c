#include <drivers/usb/usb.h>
#include <kernel/device.h>
#include <kernel/printk.h>
#include <lib/string.h>

static int usb_match(struct device *dev, struct driver *drv)
{
    /* Match based on class/subclass/protocol */
    struct usb_device *usb_dev = (struct usb_device *)dev;
    if (drv->name[0] == '\0') return 0;

    /* Class-based matching */
    if (usb_dev->class == 0x03 && strcmp(drv->name, "usb-hid") == 0) return 1;
    if (usb_dev->class == 0x00 && usb_dev->subclass == 0x00 && strcmp(drv->name, "usb-hid") == 0) return 1;

    /* Fallback: name match */
    return strcmp(dev->name, drv->name) == 0;
}

struct bus usb_bus = {
    .name = "usb",
    .match = usb_match,
    .devices = LIST_HEAD_INIT(usb_bus.devices),
    .drivers = LIST_HEAD_INIT(usb_bus.drivers),
};

void usb_bus_init(void)
{
    bus_register(&usb_bus);
    printk("usb: unified bus initialized\n");
}
