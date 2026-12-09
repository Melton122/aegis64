#include <drivers/usb/usb.h>
#include <kernel/block.h>
#include <kernel/printk.h>
#include <mm/slab.h>
#include <lib/string.h>

/* USB Mass Storage Bulk-Only Transport (BBB) protocol */
#define USB_MASS_CMD_OUT  0x00
#define USB_MASS_CMD_IN   0x80
#define USB_MASS_DATA_OUT 0x02
#define USB_MASS_DATA_IN  0x82
#define USB_MASS_STATUS   0x03

/* SCSI commands */
#define SCSI_TEST_UNIT_READY    0x00
#define SCSI_REQUEST_SENSE      0x03
#define SCSI_INQUIRY            0x12
#define SCSI_MODE_SENSE_6       0x1A
#define SCSI_START_STOP_UNIT    0x1B
#define SCSI_PREVENT_ALLOW      0x1E
#define SCSI_READ_CAPACITY_10   0x25
#define SCSI_READ_10            0x28
#define SCSI_WRITE_10           0x2A
#define SCSI_SYNC_CACHE_10      0x35

/* CBW (Command Block Wrapper) */
struct usb_mass_cbw {
    uint32_t dCBWSignature;
    uint32_t dCBWTag;
    uint32_t dCBWDataTransferLength;
    uint8_t  bmCBWFlags;
    uint8_t  bCBWLUN;
    uint8_t  bCBWCBLength;
    uint8_t  CBWCB[16];
} __attribute__((packed));

/* CSW (Command Status Wrapper) */
struct usb_mass_csw {
    uint32_t dCSWSignature;
    uint32_t dCSWTag;
    uint32_t dCSWDataResidue;
    uint8_t  bCSWStatus;
} __attribute__((packed));

#define CBW_SIGNATURE 0x43425355
#define CSW_SIGNATURE 0x53425355

struct usb_mass_dev {
    struct usb_device *usb_dev;
    struct block_device blk;
    uint32_t capacity_blocks;
    uint32_t block_size;
    uint32_t tag_counter;
};

/* Send SCSI command via BBB transport */
static int usb_mass_command(struct usb_mass_dev *dev, uint8_t *cmd, uint8_t cmd_len,
                             uint8_t flags, void *data, uint32_t data_len)
{
    struct usb_mass_cbw cbw;
    memset(&cbw, 0, sizeof(cbw));
    cbw.dCBWSignature = CBW_SIGNATURE;
    cbw.dCBWTag = dev->tag_counter++;
    cbw.dCBWDataTransferLength = data_len;
    cbw.bmCBWFlags = flags;
    cbw.bCBWLUN = 0;
    cbw.bCBWCBLength = cmd_len;
    memcpy(cbw.CBWCB, cmd, cmd_len);

    (void)dev;
    /* TODO: send CBW via USB bulk OUT endpoint
       TODO: send/receive data via USB bulk IN/OUT endpoint
       TODO: receive CSW via USB bulk IN endpoint */

    return 0;
}

/* SCSI INQUIRY */
static int usb_mass_inquiry(struct usb_mass_dev *dev)
{
    uint8_t cmd[6] = { SCSI_INQUIRY, 0, 0, 0, 96, 0 };
    uint8_t data[96];
    memset(data, 0, sizeof(data));

    int ret = usb_mass_command(dev, cmd, 6, USB_MASS_CMD_IN, data, 96);
    if (ret < 0) return -1;

    printk("usb-storage: vendor=%.8s product=%.16s rev=%.4s\n",
           data + 8, data + 16, data + 32);
    return 0;
}

/* SCSI READ CAPACITY(10) */
static int usb_mass_read_capacity(struct usb_mass_dev *dev)
{
    uint8_t cmd[10] = { SCSI_READ_CAPACITY_10, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    uint8_t data[8];

    int ret = usb_mass_command(dev, cmd, 10, USB_MASS_CMD_IN, data, 8);
    if (ret < 0) return -1;

    dev->capacity_blocks = __builtin_bswap32(*(uint32_t *)(data + 0)) + 1;
    dev->block_size = __builtin_bswap32(*(uint32_t *)(data + 4));

    printk("usb-storage: capacity=%u blocks x %u bytes\n",
           dev->capacity_blocks, dev->block_size);
    return 0;
}

/* Block read */
static int usb_mass_read_blocks(struct block_device *blk, uint64_t lba,
                                 uint32_t count, void *buf)
{
    struct usb_mass_dev *dev = (struct usb_mass_dev *)blk->priv;

    uint8_t cmd[10] = {
        SCSI_READ_10,
        0,
        (lba >> 24) & 0xFF,
        (lba >> 16) & 0xFF,
        (lba >>  8) & 0xFF,
        (lba      ) & 0xFF,
        0,
        (count >> 8) & 0xFF,
        (count     ) & 0xFF,
        0
    };

    return usb_mass_command(dev, cmd, 10, USB_MASS_CMD_IN, buf, count * 512);
}

/* Block write */
static int usb_mass_write_blocks(struct block_device *blk, uint64_t lba,
                                  uint32_t count, const void *buf)
{
    struct usb_mass_dev *dev = (struct usb_mass_dev *)blk->priv;

    uint8_t cmd[10] = {
        SCSI_WRITE_10,
        0,
        (lba >> 24) & 0xFF,
        (lba >> 16) & 0xFF,
        (lba >>  8) & 0xFF,
        (lba      ) & 0xFF,
        0,
        (count >> 8) & 0xFF,
        (count     ) & 0xFF,
        0
    };

    return usb_mass_command(dev, cmd, 10, USB_MASS_CMD_OUT, (void *)buf, count * 512);
}

static int usb_mass_probe(struct device *dev)
{
    struct usb_device *usb_dev = (struct usb_device *)dev;

    /* Check for mass storage class: class=0x08, subclass=0x06 (SCSI), proto=0x50 (BBB) */
    if (usb_dev->class != 0x08) return -1;
    if (usb_dev->subclass != 0x06) return -1;

    printk("usb-storage: found SCSI mass storage device at address %d\n", usb_dev->address);

    struct usb_mass_dev *mass = kmalloc(sizeof(struct usb_mass_dev));
    if (!mass) return -1;
    memset(mass, 0, sizeof(*mass));
    mass->usb_dev = usb_dev;
    mass->block_size = 512;
    mass->tag_counter = 1;

    /* Run SCSI commands */
    usb_mass_inquiry(mass);
    usb_mass_read_capacity(mass);

    /* Register block device */
    snprintf(mass->blk.name, sizeof(mass->blk.name), "usb%d", usb_dev->address);
    mass->blk.block_size = mass->block_size;
    mass->blk.total_blocks = mass->capacity_blocks;
    mass->blk.read_blocks = usb_mass_read_blocks;
    mass->blk.write_blocks = usb_mass_write_blocks;
    mass->blk.priv = mass;
    block_register(&mass->blk);

    return 0;
}

static struct driver usb_mass_driver = {
    .name = "usb-mass-storage",
    .probe = usb_mass_probe,
};

void usb_mass_storage_init(void)
{
    extern struct bus usb_bus;
    usb_mass_driver.bus = &usb_bus;
    driver_register(&usb_mass_driver);
    printk("usb-storage: mass storage driver registered\n");
}
