#include <drivers/usb/usb.h>
#include <kernel/printk.h>
#include <mm/slab.h>
#include <lib/string.h>

/* HID report item types */
#define HID_INPUT         0x80
#define HID_OUTPUT        0x90
#define HID_FEATURE       0xB0
#define HID_COLLECTION    0xA1
#define HID_END_COLLECTION 0xC0
#define HID_USAGE_PAGE    0x05
#define HID_USAGE         0x09
#define HID_LOGICAL_MIN   0x15
#define HID_LOGICAL_MAX   0x25
#define HID_REPORT_SIZE   0x75
#define HID_REPORT_COUNT  0x95

/* HID Usage Pages */
#define HID_UP_KEYBOARD   0x07
#define HID_UP_MOUSE      0x01

/* HID report state */
struct hid_report_state {
    uint8_t usage_page;
    uint8_t usage;
    uint8_t logical_min;
    uint8_t logical_max;
    uint8_t report_size;
    uint8_t report_count;
    int has_input;
};

/* Parse HID report descriptor */
static void hid_parse_report_desc(struct usb_hid_device *hid, const uint8_t *desc, int len)
{
    int i = 0;
    struct hid_report_state state;
    memset(&state, 0, sizeof(state));

    while (i < len) {
        uint8_t byte = desc[i];
        uint8_t bSize = byte & 0x03;
        uint8_t bType = (byte >> 2) & 0x03;
        uint8_t bTag = (byte >> 4) & 0x0F;

        if (bSize == 3) bSize = 4; /* bSize 3 means 4 bytes per HID spec */

        uint32_t value = 0;
        for (int j = 0; j < bSize; j++) {
            value |= (uint32_t)desc[i + 1 + j] << (j * 8);
        }

        if (bType == 0) { /* Main */
            if (bTag == 0x08) { /* Input */
                state.has_input = 1;
                /* Determine report type based on usage page */
                if (state.usage_page == HID_UP_KEYBOARD) {
                    hid->has_keyboard = 1;
                    hid->keyboard_report_size = (state.report_size * state.report_count) / 8;
                    printk("hid: keyboard detected (report_size=%d)\n", hid->keyboard_report_size);
                } else if (state.usage_page == HID_UP_MOUSE) {
                    hid->has_mouse = 1;
                    hid->mouse_report_size = (state.report_size * state.report_count) / 8;
                    printk("hid: mouse detected (report_size=%d)\n", hid->mouse_report_size);
                }
            }
        } else if (bType == 1) { /* Global */
            switch (bTag) {
                case 0x00: state.usage_page = value; break; /* Usage Page */
                case 0x01: state.logical_min = value; break; /* Logical Minimum */
                case 0x02: state.logical_max = value; break; /* Logical Maximum */
                case 0x07: state.report_size = value; break; /* Report Size */
                case 0x09: state.report_count = value; break; /* Report Count */
            }
        } else if (bType == 2) { /* Local */
            if (bTag == 0x00) state.usage = value; /* Usage */
        }

        i += 1 + bSize;
    }
}

/* Parse a keyboard report and extract keycodes */
static void hid_parse_keyboard(struct usb_hid_device *hid, uint8_t *data, int len)
{
    if (len < 8) return;

    uint8_t modifiers = data[0];
    uint8_t reserved = data[1];

    /* Report modifier changes */
    if (modifiers != hid->last_modifiers) {
        hid->last_modifiers = modifiers;
    }

    /* Report pressed keys (data[2..7]) */
    for (int i = 2; i < 8; i++) {
        if (data[i] == 0) continue;

        /* Check if this is a new press */
        int found = 0;
        for (int j = 0; j < 6; j++) {
            if (hid->last_keys[j] == data[i]) {
                found = 1;
                break;
            }
        }

        if (!found) {
            /* Key press event */
            if (data[i] < 128) {
                /* Basic ASCII mapping for scancode -> ASCII */
                static const char sc_to_ascii[128] = {
                    0, 0, 0, 0, 'a','b','c','d','e','f','g','h','i','j','k','l',
                    'm','n','o','p','q','r','s','t','u','v','w','x','y','z',
                    '1','2','3','4','5','6','7','8','9','0',
                    '\n', 0, '\b', '\t', ' ','-','=','[',']','\\',0,';','\'',
                    '`',',','.','/','*'
                };
                char ascii = (data[i] < 128) ? sc_to_ascii[data[i]] : 0;
                if (ascii) {
                    /* Feed to keyboard ring buffer for shell */
                    extern void keyboard_push_char(char c);
                    keyboard_push_char(ascii);
                }
            }
        }
    }

    memcpy(hid->last_keys, data + 2, 6);
}

/* Parse a mouse report */
static void hid_parse_mouse(struct usb_hid_device *hid, uint8_t *data, int len)
{
    if (len < 3) return;

    uint8_t buttons = data[0];
    int8_t dx = (int8_t)data[1];
    int8_t dy = (int8_t)data[2];

    /* Update mouse state */
    extern void mouse_update_state(int dx, int dy, int buttons);
    mouse_update_state(dx, dy, buttons);
}

void usb_hid_handle_packet(struct usb_hid_device *hid, uint8_t *data, size_t len)
{
    if (hid->has_keyboard && len >= (size_t)hid->keyboard_report_size) {
        hid_parse_keyboard(hid, data, len);
    } else if (hid->has_mouse && len >= (size_t)hid->mouse_report_size) {
        hid_parse_mouse(hid, data, len);
    }
}

static int usb_hid_probe(struct device *dev)
{
    struct usb_device *usb_dev = (struct usb_device *)dev;
    printk("usb-hid: found HID device at address %d (class=%d subclass=%d proto=%d)\n",
           usb_dev->address, usb_dev->class, usb_dev->subclass, usb_dev->protocol);

    struct usb_hid_device *hid = kmalloc(sizeof(struct usb_hid_device));
    if (!hid) {
        printk("usb-hid: OOM allocating HID device\n");
        return -1;
    }
    memset(hid, 0, sizeof(*hid));
    hid->usb_dev = usb_dev;
    hid->has_keyboard = 0;
    hid->has_mouse = 0;
    dev->priv = hid;

    /* Determine device type from protocol */
    if (usb_dev->protocol == 1) {
        hid->has_keyboard = 1;
        hid->keyboard_report_size = 8;
        printk("usb-hid: device is a keyboard\n");
    } else if (usb_dev->protocol == 2) {
        hid->has_mouse = 1;
        hid->mouse_report_size = 3;
        printk("usb-hid: device is a mouse\n");
    } else {
        /* Try to detect from class */
        printk("usb-hid: unknown HID device type (class=%d)\n", usb_dev->class);
    }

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
