#ifndef AEGIS64_DRIVERS_USB_USB_H
#define AEGIS64_DRIVERS_USB_USB_H

#include <kernel/types.h>
#include <kernel/device.h>

struct usb_device {
    struct device dev;
    uint8_t address;
    uint8_t speed;
    /* ... */
};

struct usb_hcd {
    struct device dev;
    void *priv;
    /* Operations */
};

void usb_init(void);
void uhci_init(void);
void usb_hid_init(void);
void usb_bus_init(void);

extern struct bus usb_bus;

#endif
