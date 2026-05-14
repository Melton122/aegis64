#include <drivers/usb/usb.h>
#include <kernel/device.h>
#include <kernel/printk.h>

static int usb_match(struct device *dev, struct driver *drv)
{
    (void)dev; (void)drv;
    /* Simplified match for now */
    return 1;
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
