#include <drivers/audio/hda.h>
#include <kernel/layout.h>
#include <kernel/pci.h>
#include <kernel/printk.h>
#include <mm/slab.h>
#include <mm/pmm.h>
#include <mm/vmm.h>
#include <lib/string.h>

#define HDA_REG_GCAP    0x00
#define HDA_REG_GCTL    0x08
#define HDA_REG_WAKEEN  0x0C
#define HDA_REG_RIRBCTL   0x5C
#define HDA_REG_RIRBSIZE  0x5E
#define HDA_REG_STATESTS  0x0E
#define HDA_REG_CORBLBASE 0x40
#define HDA_REG_CORBUBASE 0x44
#define HDA_REG_CORBWP    0x48
#define HDA_REG_CORBRP    0x4A
#define HDA_REG_CORBCTL   0x4C
#define HDA_REG_CORBSIZE  0x4E
#define HDA_REG_RIRBLBASE 0x50
#define HDA_REG_RIRBUBASE 0x54
#define HDA_REG_RIRBWP    0x58

/* Stream registers (Output Stream 0 is usually at 0x80 + 0x20 * 4) */
#define HDA_REG_SD_CTL    0x00
#define HDA_REG_SD_STS    0x03
#define HDA_REG_SD_LPIB   0x04
#define HDA_REG_SD_CBL    0x08
#define HDA_REG_SD_LVI    0x0C
#define HDA_REG_SD_BDLPL  0x18
#define HDA_REG_SD_BDLPU  0x1C

struct hda_bdl_entry {
    uint32_t addr_low;
    uint32_t addr_high;
    uint32_t length;
    uint32_t flags;
} __attribute__((packed));

struct hda_priv {
    uint8_t *mmio_base;
    uint32_t *corb;
    uint64_t *rirb;
    void *pcm_buffer;
    struct hda_bdl_entry *bdl;
};

/* Forward declarations */
uint64_t hda_send_verb(struct hda_priv *priv, uint8_t addr, uint16_t nid, uint32_t verb);
void hda_stream_init(struct hda_priv *priv);

static int hda_ioctl(struct device *dev, int request, void *arg)
{
    struct pci_device *pci_dev = (struct pci_device *)dev;
    struct hda_priv *priv = pci_dev->dev.priv;
    
    if (request == 1) { /* SET_VOLUME */
        uint8_t vol = *(uint8_t *)arg;
        /* Set output volume on widget 0x02 (placeholder) */
        hda_send_verb(priv, 0, 0x02, 0x300 | (vol & 0x7F));
        return 0;
    }
    return -1;
}

static int hda_probe(struct device *dev)
{
    struct pci_device *pci_dev = (struct pci_device *)dev;
    uint32_t bar0 = pci_read32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, PCI_BAR0);
    uintptr_t phys_base = bar0 & ~0xF;
    
    printk("hda: found controller at %s, mmio=0x%p\n", pci_dev->dev.name, (void *)phys_base);
    
    struct hda_priv *priv = kmalloc(sizeof(struct hda_priv));
    if (!priv) {
        printk("hda: OOM allocating private data\n");
        return -1;
    }
    priv->mmio_base = (uint8_t *)phys_to_virt(phys_base);
    
    /* Reset controller */
    uint32_t gctl = *(volatile uint32_t *)(priv->mmio_base + HDA_REG_GCTL);
    *(volatile uint32_t *)(priv->mmio_base + HDA_REG_GCTL) = gctl & ~1; /* CRST = 0 */
    while (*(volatile uint32_t *)(priv->mmio_base + HDA_REG_GCTL) & 1);
    
    *(volatile uint32_t *)(priv->mmio_base + HDA_REG_GCTL) = gctl | 1; /* CRST = 1 */
    while (!(*(volatile uint32_t *)(priv->mmio_base + HDA_REG_GCTL) & 1));
    
    printk("hda: controller reset complete\n");
    
    /* Setup CORB */
    priv->corb = pmm_alloc_page(); /* 4KB for CORB */
    memset((void *)phys_to_virt((uintptr_t)priv->corb), 0, PAGE_SIZE);
    *(volatile uint32_t *)(priv->mmio_base + HDA_REG_CORBLBASE) = (uint32_t)(uintptr_t)priv->corb;
    *(volatile uint32_t *)(priv->mmio_base + HDA_REG_CORBUBASE) = 0;
    *(volatile uint8_t *)(priv->mmio_base + HDA_REG_CORBSIZE) = 0x02; /* 256 entries */
    *(volatile uint16_t *)(priv->mmio_base + HDA_REG_CORBWP) = 0;
    *(volatile uint16_t *)(priv->mmio_base + HDA_REG_CORBRP) = (1 << 15); /* Reset RP */
    *(volatile uint8_t *)(priv->mmio_base + HDA_REG_CORBCTL) = 0x02; /* Start CORB DMA */
    
    /* Setup RIRB */
    priv->rirb = pmm_alloc_page();
    memset((void *)phys_to_virt((uintptr_t)priv->rirb), 0, PAGE_SIZE);
    *(volatile uint32_t *)(priv->mmio_base + HDA_REG_RIRBLBASE) = (uint32_t)(uintptr_t)priv->rirb;
    *(volatile uint32_t *)(priv->mmio_base + HDA_REG_RIRBUBASE) = 0;
    *(volatile uint8_t *)(priv->mmio_base + HDA_REG_RIRBSIZE) = 0x02; /* 256 entries */
    *(volatile uint16_t *)(priv->mmio_base + HDA_REG_RIRBWP) = (1 << 15); /* Reset WP */
    *(volatile uint8_t *)(priv->mmio_base + HDA_REG_RIRBCTL) = 0x02; /* Start RIRB DMA */
    
    /* Enumerate Codecs */
    uint16_t statests = *(volatile uint16_t *)(priv->mmio_base + HDA_REG_STATESTS);
    for (int i = 0; i < 15; i++) {
        if (statests & (1 << i)) {
            /* Query Vendor ID (verb 0xF0000) */
            uint64_t vendor = hda_send_verb(priv, i, 0, 0xF0000);
            printk("hda: codec %d vendor 0x%lx\n", i, vendor >> 32);
            
            /* Check for HDMI/DP (Simplified check for this demo) */
            if ((vendor >> 32) == 0x80862807) { /* Intel HDMI Codec */
                printk("hda: found Intel HDMI codec on slot %d\n", i);
            }
        }
    }
    
    pci_dev->dev.priv = priv;
    pci_dev->dev.ioctl = hda_ioctl;
    
    return 0;
}

uint64_t hda_send_verb(struct hda_priv *priv, uint8_t addr, uint16_t nid, uint32_t verb)
{
    uint32_t command = (addr << 28) | (nid << 20) | verb;
    uint16_t wp = *(volatile uint16_t *)(priv->mmio_base + HDA_REG_CORBWP);
    wp = (wp + 1) & 0xFF;
    
    ((uint32_t *)phys_to_virt((uintptr_t)priv->corb))[wp] = command;
    *(volatile uint16_t *)(priv->mmio_base + HDA_REG_CORBWP) = wp;
    
    /* Wait for response in RIRB (polling for simplicity) */
    while (*(volatile uint16_t *)(priv->mmio_base + HDA_REG_RIRBWP) == 0);
    return ((uint64_t *)phys_to_virt((uintptr_t)priv->rirb))[1];
}

void hda_stream_init(struct hda_priv *priv)
{
    /* Use Output Stream 0 (Index 4) */
    uint8_t *stream_base = priv->mmio_base + 0x80 + (4 * 0x20);
    
    /* Setup BDL */
    priv->bdl = pmm_alloc_page();
    struct hda_bdl_entry *bdl = (struct hda_bdl_entry *)phys_to_virt((uintptr_t)priv->bdl);
    memset(bdl, 0, PAGE_SIZE);
    
    priv->pcm_buffer = pmm_alloc_pages(4); /* 64KB audio buffer */
    memset((void *)phys_to_virt((uintptr_t)priv->pcm_buffer), 0, 64*1024);
    
    bdl[0].addr_low = (uint32_t)(uintptr_t)priv->pcm_buffer;
    bdl[0].addr_high = 0;
    bdl[0].length = 64 * 1024;
    bdl[0].flags = 1; /* Interrupt on completion */
    
    *(volatile uint32_t *)(stream_base + HDA_REG_SD_BDLPL) = (uint32_t)(uintptr_t)priv->bdl;
    *(volatile uint32_t *)(stream_base + HDA_REG_SD_BDLPU) = 0;
    *(volatile uint32_t *)(stream_base + HDA_REG_SD_CBL) = 64 * 1024;
    *(volatile uint16_t *)(stream_base + HDA_REG_SD_LVI) = 0;
    
    /* Set stream ID to 1 */
    uint32_t ctl = *(volatile uint32_t *)(stream_base + HDA_REG_SD_CTL);
    *(volatile uint32_t *)(stream_base + HDA_REG_SD_CTL) = (ctl & 0xFF0FFFFF) | (1 << 20) | 2; /* RUN = 1 */
    
    printk("hda: output stream initialized and running\n");
}

static struct pci_driver hda_driver = {
    .drv = {
        .name = "hda",
        .probe = hda_probe,
    },
    .vendor_id = 0xFFFF,
    .device_id = 0xFFFF,
    .class_code = 0x04,
    .subclass = 0x03,
};

void hda_init(void)
{
    extern struct bus pci_bus;
    hda_driver.drv.bus = &pci_bus;
    driver_register(&hda_driver.drv);
}
