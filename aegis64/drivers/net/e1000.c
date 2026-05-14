#include <arch/x86_64/idt.h>
#include <arch/x86_64/ioapic.h>
#include <kernel/pci.h>
#include <kernel/printk.h>
#include <mm/pmm.h>
#include <mm/slab.h>
#include <mm/vmm.h>
#include <net/net.h>
#include <lib/string.h>

#define E1000_VENDOR_INTEL 0x8086
#define E1000_DEV_82540EM  0x100E

/* Register Offsets */
#define E1000_REG_CTRL     0x0000
#define E1000_REG_STATUS   0x0008
#define E1000_REG_EECD     0x0010
#define E1000_REG_ICR      0x00C0
#define E1000_REG_IMS      0x00D0
#define E1000_REG_RCTL     0x0100
#define E1000_REG_TCTL     0x0400
#define E1000_REG_RDBAL    0x2800
#define E1000_REG_RDBAH    0x2804
#define E1000_REG_RDLEN    0x2808
#define E1000_REG_RDH      0x2810
#define E1000_REG_RDT      0x2818
#define E1000_REG_TDBAL    0x3800
#define E1000_REG_TDBAH    0x3804
#define E1000_REG_TDLEN    0x3808
#define E1000_REG_TDH      0x3810
#define E1000_REG_TDT      0x3818
#define E1000_REG_MTA      0x5200
#define E1000_REG_RAL      0x5400
#define E1000_REG_RAH      0x5404

struct e1000_rx_desc {
    uint64_t addr;
    uint16_t length;
    uint16_t checksum;
    uint8_t status;
    uint8_t errors;
    uint16_t special;
} __attribute__((packed));

struct e1000_tx_desc {
    uint64_t addr;
    uint16_t length;
    uint8_t cso;
    uint8_t cmd;
    uint8_t status;
    uint8_t css;
    uint16_t special;
} __attribute__((packed));

#define E1000_NUM_RX_DESC 128
#define E1000_NUM_TX_DESC 128

struct e1000_priv {
    uint8_t *mmio_base;
    struct e1000_rx_desc *rx_descs;
    struct e1000_tx_desc *tx_descs;
    uintptr_t rx_phys;
    uintptr_t tx_phys;
    
    struct net_device *net_dev;
};

static void e1000_write(struct e1000_priv *priv, uint32_t reg, uint32_t val)
{
    *(volatile uint32_t *)(priv->mmio_base + reg) = val;
}

static uint32_t e1000_read(struct e1000_priv *priv, uint32_t reg)
{
    return *(volatile uint32_t *)(priv->mmio_base + reg);
}

static void e1000_setup_rx(struct e1000_priv *priv)
{
    /* Allocate 128 descriptors * 16 bytes = 2048 bytes (half a page) */
    void *desc_phys = pmm_alloc_page();
    priv->rx_phys = (uintptr_t)desc_phys;
    priv->rx_descs = (struct e1000_rx_desc *)phys_to_virt(priv->rx_phys);
    memset(priv->rx_descs, 0, PAGE_SIZE);

    for (int i = 0; i < E1000_NUM_RX_DESC; i++) {
        void *buffer_phys = pmm_alloc_page();
        priv->rx_descs[i].addr = (uint64_t)(uintptr_t)buffer_phys;
        priv->rx_descs[i].status = 0;
    }

    e1000_write(priv, E1000_REG_RDBAL, (uint32_t)priv->rx_phys);
    e1000_write(priv, E1000_REG_RDBAH, 0);
    e1000_write(priv, E1000_REG_RDLEN, E1000_NUM_RX_DESC * 16);
    e1000_write(priv, E1000_REG_RDH, 0);
    e1000_write(priv, E1000_REG_RDT, E1000_NUM_RX_DESC - 1);
    
    /* RCTL: EN (bit 1), SECRC (bit 26), BAM (bit 15), AS (bits 17:16 for 2048B) */
    e1000_write(priv, E1000_REG_RCTL, (1 << 1) | (1 << 15) | (1 << 26));
}

static void e1000_setup_tx(struct e1000_priv *priv)
{
    void *desc_phys = pmm_alloc_page();
    priv->tx_phys = (uintptr_t)desc_phys;
    priv->tx_descs = (struct e1000_tx_desc *)phys_to_virt(priv->tx_phys);
    memset(priv->tx_descs, 0, PAGE_SIZE);

    e1000_write(priv, E1000_REG_TDBAL, (uint32_t)priv->tx_phys);
    e1000_write(priv, E1000_REG_TDBAH, 0);
    e1000_write(priv, E1000_REG_TDLEN, E1000_NUM_TX_DESC * 16);
    e1000_write(priv, E1000_REG_TDH, 0);
    e1000_write(priv, E1000_REG_TDT, 0);

    /* TCTL: EN (bit 1), PSP (bit 3) */
    e1000_write(priv, E1000_REG_TCTL, (1 << 1) | (1 << 3));
}

static int e1000_transmit(struct net_device *dev, const void *data, size_t len)
{
    struct e1000_priv *priv = dev->priv;
    uint32_t tail = e1000_read(priv, E1000_REG_TDT);
    
    struct e1000_tx_desc *desc = &priv->tx_descs[tail];
    /* For simplicity, we assume data is in a permanent buffer. 
       Proper driver would use a TX buffer pool. */
    /* Since we only use 128 descriptors, we can just copy to a fixed page. */
    static uint8_t *tx_buffer = NULL;
    static uintptr_t tx_buffer_phys;
    if (!tx_buffer) {
        void *p = pmm_alloc_page();
        tx_buffer = (uint8_t *)phys_to_virt((uintptr_t)p);
        tx_buffer_phys = (uintptr_t)p;
    }
    
    memcpy(tx_buffer, data, len);
    desc->addr = tx_buffer_phys;
    desc->length = (uint16_t)len;
    desc->cmd = (1 << 0) | (1 << 1) | (1 << 3); /* EOP, IFCS, RS */
    desc->status = 0;

    e1000_write(priv, E1000_REG_TDT, (tail + 1) % E1000_NUM_TX_DESC);
    while (!(desc->status & 0x0F)); /* Wait for completion */
    
    return 0;
}

static struct net_device *e1000_net_dev = NULL;

void e1000_handle_interrupt(void)
{
    if (!e1000_net_dev) return;
    struct e1000_priv *priv = e1000_net_dev->priv;
    
    uint32_t status = e1000_read(priv, E1000_REG_ICR);
    if (status & (1 << 7)) { /* Receiver Timer Interrupt / Packet received */
        uint32_t tail = e1000_read(priv, E1000_REG_RDT);
        uint32_t head = (tail + 1) % E1000_NUM_RX_DESC;

        while (priv->rx_descs[head].status & 0x01) {
            void *packet = (void *)phys_to_virt(priv->rx_descs[head].addr);
            net_receive(e1000_net_dev, packet, priv->rx_descs[head].length);
            
            priv->rx_descs[head].status = 0;
            e1000_write(priv, E1000_REG_RDT, head);
            head = (head + 1) % E1000_NUM_RX_DESC;
        }
    }
}

static const struct net_device_ops e1000_ops = {
    .transmit = e1000_transmit,
};

static int e1000_probe(struct device *dev)
{
    struct pci_device *pci_dev = (struct pci_device *)dev;
    
    /* Enable PCI bus mastering */
    uint16_t command = pci_read16(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, 0x04);
    pci_write16(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, 0x04, command | (1 << 2));

    uint32_t bar0 = pci_read32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, PCI_BAR0);
    uintptr_t phys_base = bar0 & ~0xF;
    
    struct e1000_priv *priv = kmalloc(sizeof(struct e1000_priv));
    if (!priv) {
        printk("e1000: OOM allocating private data\n");
        return -1;
    }
    memset(priv, 0, sizeof(*priv));
    priv->mmio_base = (uint8_t *)phys_to_virt(phys_base);

    struct net_device *net_dev = kmalloc(sizeof(struct net_device));
    if (!net_dev) {
        printk("e1000: OOM allocating net_device\n");
        kfree(priv);
        return -1;
    }
    memset(net_dev, 0, sizeof(*net_dev));
    strcpy(net_dev->name, "eth1");
    
    uint32_t ral = e1000_read(priv, E1000_REG_RAL);
    uint32_t rah = e1000_read(priv, E1000_REG_RAH);
    net_dev->mac[0] = (uint8_t)(ral & 0xFF);
    net_dev->mac[1] = (uint8_t)((ral >> 8) & 0xFF);
    net_dev->mac[2] = (uint8_t)((ral >> 16) & 0xFF);
    net_dev->mac[3] = (uint8_t)((ral >> 24) & 0xFF);
    net_dev->mac[4] = (uint8_t)(rah & 0xFF);
    net_dev->mac[5] = (uint8_t)((rah >> 8) & 0xFF);
    
    net_dev->ops = &e1000_ops;
    net_dev->priv = priv;
    priv->net_dev = net_dev;

    if (net_dev->mac[0] == 0 && net_dev->mac[1] == 0) {
        net_dev->mac[0] = 0x52; net_dev->mac[1] = 0x54; net_dev->mac[2] = 0x00;
        net_dev->mac[3] = 0x12; net_dev->mac[4] = 0x34; net_dev->mac[5] = 0x57;
    }

    e1000_setup_rx(priv);
    e1000_setup_tx(priv);
    e1000_net_dev = net_dev;
    
    uint8_t vector = 0x41;
    idt_register_irq_handler(vector, e1000_handle_interrupt);
    ioapic_set_redirection(pci_dev->irq, vector, 0);

    e1000_write(priv, E1000_REG_IMS, (1 << 2) | (1 << 7));
    net_register_device(net_dev);
    return 0;
}

static struct pci_driver e1000_driver = {
    .drv = {
        .name = "e1000",
        .probe = e1000_probe,
    },
    .vendor_id = 0x8086,
    .device_id = 0x100E,
    .class_code = 0x02,
    .subclass = 0x00,
};

void e1000_init(void)
{
    extern struct bus pci_bus;
    e1000_driver.drv.bus = &pci_bus;
    driver_register(&e1000_driver.drv);
}

