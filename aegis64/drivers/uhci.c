#include <drivers/usb/usb.h>
#include <kernel/pci.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <mm/pmm.h>
#include <mm/slab.h>
#include <arch/x86_64/io.h>
#include <lib/string.h>

/* UHCI register offsets (I/O) */
#define UHCI_REG_USBCMD    0x00
#define UHCI_REG_USBSTS    0x02
#define UHCI_REG_USBINTR   0x04
#define UHCI_REG_FRNUM     0x06
#define UHCI_REG_FRBASEADD 0x08
#define UHCI_REG_SOFMOD    0x0C
#define UHCI_REG_PORTSC1   0x10
#define UHCI_REG_PORTSC2   0x12

/* USBCMD bits */
#define UHCI_CMD_RS        (1 << 0)
#define UHCI_CMD_HCRESET   (1 << 1)
#define UHCI_CMD_GSRESET   (1 << 2)

/* USBSTS bits */
#define UHCI_STS_HCHALTED  (1 << 0)
#define UHCI_STS_HCPERR    (1 << 2)

/* Port status bits */
#define UHCI_PORT_CCS      (1 << 0)  /* Current Connect Status */
#define UHCI_PORT_PED      (1 << 2)  /* Port Enable/Disable */
#define UHCI_PORT_PR       (1 << 9)  /* Port Reset */
#define UHCI_PORT_CSC      (1 << 1)  /* Connect Status Change */

/* TD link bits */
#define QH_TERMINATE      0x01
#define QH_DEPTH_FIRST     0x02
#define TD_TERMINATE       0x01
#define TD_VFF             0x02

/* Setup packet */
struct usb_setup_packet {
    uint8_t  bmRequestType;
    uint8_t  bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
} __attribute__((packed));

/* UHCI Transfer Descriptor */
struct uhci_td {
    uint32_t link;
    uint32_t control;  /* ActLen, IOC, CERR, CDTD, Token */
    uint32_t buffer;
    uint32_t status;   /* Actual length, bit stuffing, CRC, NAK, STALL, etc. */
} __attribute__((packed));

/* UHCI Queue Head */
struct uhci_qh {
    uint32_t head_link;
    uint32_t element_link;
} __attribute__((packed));

#define TD_MAX 32
#define QH_MAX 16

struct uhci_priv {
    uint16_t io_base;
    struct uhci_td *td_pool;
    struct uhci_qh *qh_pool;
    uint32_t td_phys;
    uint32_t qh_phys;
    uint32_t *frame_list;
    uint32_t frame_list_phys;
    int next_td;
    int next_qh;
    spinlock_t lock;
};

/* Allocate a TD from pool */
static struct uhci_td *uhci_alloc_td(struct uhci_priv *priv)
{
    if (priv->next_td >= TD_MAX) return NULL;
    struct uhci_td *td = &priv->td_pool[priv->next_td++];
    memset(td, 0, sizeof(*td));
    td->link = TD_TERMINATE;
    return td;
}

/* Allocate a QH from pool */
static struct uhci_qh *uhci_alloc_qh(struct uhci_priv *priv)
{
    if (priv->next_qh >= QH_MAX) return NULL;
    struct uhci_qh *qh = &priv->qh_pool[priv->next_qh++];
    qh->head_link = QH_TERMINATE;
    qh->element_link = TD_TERMINATE;
    return qh;
}

/* Perform a control transfer (simplified: setup + data + status) */
static int uhci_control_transfer(struct uhci_priv *priv, uint8_t addr, uint8_t ep,
                                  struct usb_setup_packet *setup, void *data, int data_len)
{
    spinlock_acquire(&priv->lock);

    struct uhci_td *td_setup = uhci_alloc_td(priv);
    struct uhci_td *td_data = NULL;
    struct uhci_td *td_status = uhci_alloc_td(priv);

    if (!td_setup || !td_status) {
        spinlock_release(&priv->lock);
        return -1;
    }

    /* Setup TD */
    uint32_t setup_token = (addr & 0x7F) | ((ep & 0xF) << 7) | (0x2D << 19); /* SETUP, PID=0x2D */
    td_setup->control = setup_token | TD_VFF;
    td_setup->buffer = (uint32_t)(uintptr_t)setup;
    td_setup->status = 0; /* Will be filled by hardware */

    if (data && data_len > 0) {
        td_data = uhci_alloc_td(priv);
        if (!td_data) { spinlock_release(&priv->lock); return -1; }

        uint8_t pid = (setup->bmRequestType & 0x80) ? 0x69 : 0xE1; /* IN or OUT */
        uint32_t data_token = (addr & 0x7F) | ((ep & 0xF) << 7) | ((uint32_t)pid << 19);
        td_data->control = data_token | TD_VFF;
        td_data->buffer = (uint32_t)(uintptr_t)data;
        td_data->link = td_status - priv->td_pool;

        td_setup->link = td_data - priv->td_pool;
    } else {
        td_setup->link = td_status - priv->td_pool;
    }

    /* Status TD (empty IN/OUT) */
    uint8_t status_pid = (setup->bmRequestType & 0x80) ? 0xE1 : 0x69;
    uint32_t status_token = (addr & 0x7F) | ((ep & 0xF) << 7) | ((uint32_t)status_pid << 19);
    td_status->control = status_token | TD_VFF;
    td_status->buffer = 0;
    td_status->link = TD_TERMINATE;

    /* Start schedule */
    priv->frame_list[0] = priv->td_phys + (td_setup - priv->td_pool) * sizeof(struct uhci_td);
    outw(priv->io_base + UHCI_REG_FRNUM, 0);
    outw(priv->io_base + UHCI_REG_USBCMD, UHCI_CMD_RS);

    /* Wait for completion (max 50ms) */
    for (int i = 0; i < 50000; i++) {
        if (td_status->status & 0x80000000) { /* Active bit cleared by HW */
            break;
        }
        /* Check for errors */
        if (td_status->status & 0x7E) { /* Any error bit */
            outw(priv->io_base + UHCI_REG_USBCMD, 0);
            spinlock_release(&priv->lock);
            return -1;
        }
    }

    /* Stop schedule */
    outw(priv->io_base + UHCI_REG_USBCMD, 0);
    priv->frame_list[0] = QH_TERMINATE;

    spinlock_release(&priv->lock);
    return 0;
}

/* Get device descriptor */
static int uhci_get_descriptor(struct uhci_priv *priv, uint8_t addr, uint8_t desc_type,
                                void *buf, uint16_t len)
{
    struct usb_setup_packet setup = {
        .bmRequestType = 0x80,
        .bRequest = 0x06, /* GET_DESCRIPTOR */
        .wValue = (desc_type << 8),
        .wIndex = 0,
        .wLength = len,
    };
    return uhci_control_transfer(priv, addr, 0, &setup, buf, len);
}

/* Set address */
static int uhci_set_address(struct uhci_priv *priv, uint8_t new_addr)
{
    struct usb_setup_packet setup = {
        .bmRequestType = 0x00,
        .bRequest = 0x05, /* SET_ADDRESS */
        .wValue = new_addr,
        .wIndex = 0,
        .wLength = 0,
    };
    return uhci_control_transfer(priv, 0, 0, &setup, NULL, 0);
}

/* Get string descriptor */
static int uhci_get_string(struct uhci_priv *priv, uint8_t addr, uint8_t index,
                            void *buf, uint16_t len)
{
    struct usb_setup_packet setup = {
        .bmRequestType = 0x80,
        .bRequest = 0x06, /* GET_DESCRIPTOR */
        .wValue = (0x03 << 8) | index, /* STRING descriptor */
        .wIndex = 0x0409, /* English */
        .wLength = len,
    };
    return uhci_control_transfer(priv, addr, 0, &setup, buf, len);
}

/* Reset port */
static void uhci_reset_port(struct uhci_priv *priv, int port)
{
    uint16_t port_reg = priv->io_base + UHCI_REG_PORTSC1 + (port * 2);

    /* Assert reset */
    outw(port_reg, UHCI_PORT_PR);
    for (volatile int i = 0; i < 100000; i++);

    /* De-assert reset */
    outw(port_reg, 0);
    for (volatile int i = 0; i < 100000; i++);

    /* Enable port */
    outw(port_reg, UHCI_PORT_PED);
    for (volatile int i = 0; i < 100000; i++);

    printk("uhci: port %d reset and enabled\n", port);
}

/* Enumerate devices on a port */
static void uhci_enumerate(struct uhci_priv *priv, int port)
{
    uint16_t port_reg = priv->io_base + UHCI_REG_PORTSC1 + (port * 2);
    uint16_t status = inw(port_reg);

    if (!(status & UHCI_PORT_CCS)) {
        return; /* No device connected */
    }

    printk("uhci: device detected on port %d\n", port);

    uhci_reset_port(priv, port);

    /* Allocate and configure device at address 1 */
    uint8_t dev_addr = 1;
    if (uhci_set_address(priv, dev_addr) < 0) {
        printk("uhci: failed to set address on port %d\n", port);
        return;
    }

    /* Get device descriptor */
    struct {
        uint8_t  bLength;
        uint8_t  bDescriptorType;
        uint16_t bcdUSB;
        uint8_t  bDeviceClass;
        uint8_t  bDeviceSubClass;
        uint8_t  bDeviceProtocol;
        uint8_t  bMaxPacketSize0;
        uint16_t idVendor;
        uint16_t idProduct;
        uint16_t bcdDevice;
        uint8_t  iManufacturer;
        uint8_t  iProduct;
        uint8_t  iSerialNumber;
        uint8_t  bNumConfigurations;
    } __attribute__((packed)) dev_desc;

    memset(&dev_desc, 0, sizeof(dev_desc));
    if (uhci_get_descriptor(priv, dev_addr, 0x01, &dev_desc, 8) < 0) {
        printk("uhci: failed to get device descriptor on port %d\n", port);
        return;
    }

    printk("uhci: device %d:%04x class=%d subclass=%d proto=%d\n",
           dev_addr, dev_desc.idVendor, dev_desc.bDeviceClass,
           dev_desc.bDeviceSubClass, dev_desc.bDeviceProtocol);

    /* Get full device descriptor */
    uhci_get_descriptor(priv, dev_addr, 0x01, &dev_desc, sizeof(dev_desc));

    /* Get string descriptor for manufacturer */
    if (dev_desc.iManufacturer) {
        uint8_t str_buf[64];
        memset(str_buf, 0, sizeof(str_buf));
        if (uhci_get_string(priv, dev_addr, dev_desc.iManufacturer, str_buf, sizeof(str_buf)) == 0) {
            printk("uhci: manufacturer: ");
            /* String descriptors are UTF-16LE; skip first 2 bytes (header) */
            for (int i = 2; i < str_buf[0] && i < sizeof(str_buf); i += 2) {
                char c = str_buf[i];
                if (c >= 0x20 && c < 0x7F) printk("%c", c);
            }
            printk("\n");
        }
    }

    /* Create USB device struct */
    struct usb_device *usb_dev = kmalloc(sizeof(struct usb_device));
    if (usb_dev) {
        memset(usb_dev, 0, sizeof(*usb_dev));
        usb_dev->address = dev_addr;
        usb_dev->port = port;
        usb_dev->vendor_id = dev_desc.idVendor;
        usb_dev->product_id = dev_desc.idProduct;
        usb_dev->class = dev_desc.bDeviceClass;
        usb_dev->subclass = dev_desc.bDeviceSubClass;
        usb_dev->protocol = dev_desc.bDeviceProtocol;
        usb_dev->max_packet_size = dev_desc.bMaxPacketSize0;

        /* Try to match HID driver */
        extern struct bus usb_bus;
        usb_dev->dev.bus = &usb_bus;
        snprintf(usb_dev->dev.name, sizeof(usb_dev->dev.name), "usb%d", dev_addr);
        device_register(&usb_dev->dev);
    }
}

static int uhci_probe(struct device *dev)
{
    struct pci_device *pci_dev = (struct pci_device *)dev;
    uint32_t bar0 = pci_read32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, PCI_BAR0);
    if (!(bar0 & 1)) return -1; /* Must be I/O */

    uint16_t io_base = bar0 & 0xFFFE;
    printk("uhci: found controller at %s, io_base=0x%x\n", pci_dev->dev.name, io_base);

    struct uhci_priv *priv = kmalloc(sizeof(struct uhci_priv));
    if (!priv) return -1;
    memset(priv, 0, sizeof(*priv));
    priv->io_base = io_base;
    spinlock_init(&priv->lock);

    /* Reset controller */
    outw(io_base + UHCI_REG_USBCMD, UHCI_CMD_HCRESET);
    for (volatile int i = 0; i < 100000; i++);

    /* Allocate frame list (1024 entries x 4 bytes) */
    void *fl_phys = pmm_alloc_page();
    if (!fl_phys) return -1;
    priv->frame_list = (uint32_t *)phys_to_virt((uintptr_t)fl_phys);
    priv->frame_list_phys = (uint32_t)(uintptr_t)fl_phys;
    memset(priv->frame_list, 0, PAGE_SIZE);

    /* Allocate TD and QH pools */
    void *td_phys = pmm_alloc_page();
    void *qh_phys = pmm_alloc_page();
    if (!td_phys || !qh_phys) return -1;

    priv->td_pool = (struct uhci_td *)phys_to_virt((uintptr_t)td_phys);
    priv->qh_pool = (struct uhci_qh *)phys_to_virt((uintptr_t)qh_phys);
    priv->td_phys = (uint32_t)(uintptr_t)td_phys;
    priv->qh_phys = (uint32_t)(uintptr_t)qh_phys;
    memset(priv->td_pool, 0, PAGE_SIZE);
    memset(priv->qh_pool, 0, PAGE_SIZE);

    /* Set frame list base address */
    outl(io_base + UHCI_REG_FRBASEADD, priv->frame_list_phys);

    /* Set SOF modifier */
    outb(io_base + UHCI_REG_SOFMOD, 0x40); /* ~1ms frame interval */

    /* Start the host controller */
    outw(io_base + UHCI_REG_USBCMD, UHCI_CMD_RS);
    for (volatile int i = 0; i < 100000; i++);

    printk("uhci: controller started on port 0x%x\n", io_base);

    /* Enumerate devices on both ports */
    uhci_enumerate(priv, 0);
    uhci_enumerate(priv, 1);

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
