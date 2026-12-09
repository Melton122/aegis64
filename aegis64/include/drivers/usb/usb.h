#ifndef AEGIS64_DRIVERS_USB_USB_H
#define AEGIS64_DRIVERS_USB_USB_H

#include <kernel/types.h>
#include <kernel/device.h>

struct usb_device {
    struct device dev;
    uint8_t address;
    uint8_t speed;
    uint8_t port;
    uint16_t vendor_id;
    uint16_t product_id;
    uint8_t class;
    uint8_t subclass;
    uint8_t protocol;
    uint8_t max_packet_size;
};

struct usb_hcd {
    struct device dev;
    void *priv;
};

struct usb_hid_device {
    struct usb_device *usb_dev;
    int has_keyboard;
    int has_mouse;
    uint8_t keyboard_report_size;
    uint8_t mouse_report_size;
    uint8_t last_modifiers;
    uint8_t last_keys[6];
};

void usb_init(void);
void uhci_init(void);
void usb_hid_init(void);
void usb_bus_init(void);

extern struct bus usb_bus;

#endif
