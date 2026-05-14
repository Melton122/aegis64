#include <drivers/usb/usb.h>
#include <kernel/printk.h>
#include <mm/slab.h>
#include <lib/string.h>

struct usb_hid_device {
    struct usb_device *usb_dev;
    /* HID specific data */
};

void usb_hid_handle_packet(struct usb_hid_device *hid, uint8_t *data, size_t len)
{
    (void)hid;

    /* Basic 8-byte HID keyboard report:
       [0] modifiers, [1] reserved, [2..7] keycodes */
    if (len < 8) return;
    
    if (data[2]) {
        /* We have a key! (Very simple mapping for now) */
        /* In a real OS, we'd send this to the input subsystem. */
    }
}

static int usb_hid_probe(struct device *dev)
{
    struct usb_device *usb_dev = (struct usb_device *)dev;
    printk("usb: found HID device at address %d\n", usb_dev->address);
    
    struct usb_hid_device *hid = kmalloc(sizeof(struct usb_hid_device));
    if (!hid) {
        printk("usb-hid: OOM allocating HID device\n");
        return -1;
    }
    hid->usb_dev = usb_dev;
    dev->priv = hid;
    
    return 0;
}

static struct driver usb_hid_driver = {
    .name = "usb-hid",
    .probe = usb_hid_probe,
};

void usb_hid_init(void)
{
    extern struct bus usb_bus;
    usb_hid_driver.bus = &usb_bus;
    driver_register(&usb_hid_driver);
}
