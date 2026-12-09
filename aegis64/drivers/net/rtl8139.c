#include <arch/x86_64/io.h>
#include <kernel/pci.h>
#include <kernel/printk.h>
#include <arch/x86_64/idt.h>
#include <arch/x86_64/ioapic.h>
#include <mm/pmm.h>
#include <mm/vmm.h>
#include <net/net.h>
#include <lib/string.h>
#include <mm/slab.h>

#define RTL8139_VENDOR_ID 0x10EC
#define RTL8139_DEVICE_ID 0x8139

/* Registers */
#define RTL_REG_MAC0     0x00
#define RTL_REG_RBSTART  0x30
#define RTL_REG_COMMAND  0x37
#define RTL_REG_CAPR     0x38
#define RTL_REG_IMR      0x3C
#define RTL_REG_ISR      0x3E
#define RTL_REG_TCR      0x40
#define RTL_REG_RCR      0x44
#define RTL_REG_CONFIG1  0x52

#define RTL_CMD_RESET    0x10
#define RTL_CMD_RE_ENABLE 0x08
#define RTL_CMD_TE_ENABLE 0x04
#define RTL_CMD_BUF_EMPTY 0x01

static struct net_device *rtl8139_net_dev = NULL;

void rtl8139_handle_interrupt(struct net_device *dev);

void rtl8139_handler_wrapper(void)
{
    if (rtl8139_net_dev)
        rtl8139_handle_interrupt(rtl8139_net_dev);
}

struct rtl8139_priv {
    uint16_t io_base;
    uint8_t *rx_buffer;
    uintptr_t rx_buffer_phys;
    uint32_t rx_read_ptr;
    
    uint8_t *tx_buffers[4];
    uintptr_t tx_buffers_phys[4];
    int tx_cur;
    
    struct net_device *net_dev;
};

static int rtl8139_transmit(struct net_device *dev, const void *data, size_t len)
{
    struct rtl8139_priv *priv = dev->priv;
    if (len > 1792) return -1;

    uint16_t io_base = priv->io_base;
    int tx_idx = priv->tx_cur;

    /* Copy data to the current TX buffer */
    memcpy(priv->tx_buffers[tx_idx], data, len);

    /* Set the length and clear the OWN bit to start transmission */
    /* TSD register: bits 0-12 are length, bit 13 is OWN (0 means NIC owns it, 1 means host owns it) 
       Wait, actually for RTL8139, setting the length in TSD starts it. 
       The OWN bit (bit 13) is set by the NIC when transmission is complete. */
    outl(io_base + 0x10 + (tx_idx * 4), (uint32_t)len);

    priv->tx_cur = (tx_idx + 1) % 4;
    return 0;
}

void rtl8139_handle_interrupt(struct net_device *dev)
{
    struct rtl8139_priv *priv = dev->priv;
    uint16_t io_base = priv->io_base;
    uint16_t status = inw(io_base + RTL_REG_ISR);
    outw(io_base + RTL_REG_ISR, status); /* Acknowledge */

    if (status & 1) { /* Receive OK */
        while (!(inb(io_base + RTL_REG_COMMAND) & RTL_CMD_BUF_EMPTY)) {
            uint16_t *header = (uint16_t *)(priv->rx_buffer + priv->rx_read_ptr);
            uint16_t rx_status = header[0];
            uint16_t rx_len = header[1];

            if (!(rx_status & 1)) { /* Error */
                break;
            }

            void *packet_data = priv->rx_buffer + priv->rx_read_ptr + 4;
            net_receive(dev, packet_data, rx_len - 4);

            priv->rx_read_ptr = (priv->rx_read_ptr + rx_len + 4 + 3) & ~3;
            priv->rx_read_ptr %= 8192; /* 8KB buffer */
            outw(io_base + RTL_REG_CAPR, (uint16_t)priv->rx_read_ptr - 16);
        }
    }
    
    if (status & (1 << 2)) { /* Transmit OK */
        /* We could signal a condition variable here if we had synchronous transmit */
    }
}

static const struct net_device_ops rtl8139_ops = {
    .transmit = rtl8139_transmit,
};

static int rtl8139_probe(struct device *dev)
{
    struct pci_device *pci_dev = (struct pci_device *)dev;
    uint16_t io_base = pci_read32(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, PCI_BAR0) & ~0x3;

    /* Enable PCI bus mastering */
    uint16_t command = pci_read16(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, 0x04);
    pci_write16(pci_dev->bus_nr, pci_dev->slot, pci_dev->function, 0x04, command | (1 << 2));

    struct rtl8139_priv *priv = kmalloc(sizeof(struct rtl8139_priv));
    if (!priv) {
        printk("rtl8139: OOM allocating private data\n");
        return -1;
    }
    memset(priv, 0, sizeof(*priv));
    priv->io_base = io_base;

    /* Power on */
    outb(io_base + RTL_REG_CONFIG1, 0x00);
    /* Reset */
    outb(io_base + RTL_REG_COMMAND, RTL_CMD_RESET);
    while (inb(io_base + RTL_REG_COMMAND) & RTL_CMD_RESET);

    /* Allocate RX buffer */
    void *rx_phys = pmm_alloc_pages(4); /* 16KB */
    priv->rx_buffer_phys = (uintptr_t)rx_phys;
    priv->rx_buffer = (uint8_t *)phys_to_virt((uintptr_t)rx_phys);
    memset(priv->rx_buffer, 0, 16384);
    outl(io_base + RTL_REG_RBSTART, (uint32_t)priv->rx_buffer_phys);

    /* Allocate TX buffers */
    for (int i = 0; i < 4; i++) {
        void *tx_phys = pmm_alloc_page();
        priv->tx_buffers_phys[i] = (uintptr_t)tx_phys;
        priv->tx_buffers[i] = (uint8_t *)phys_to_virt((uintptr_t)tx_phys);
        outl(io_base + 0x20 + (i * 4), (uint32_t)priv->tx_buffers_phys[i]);
    }
    priv->tx_cur = 0;

    outw(io_base + RTL_REG_IMR, 0x000D); /* ROK, TOK, TER */
    outl(io_base + RTL_REG_RCR, 0x0000000F | (1 << 7));
    outb(io_base + RTL_REG_COMMAND, RTL_CMD_RE_ENABLE | RTL_CMD_TE_ENABLE);

    struct net_device *net_dev = kmalloc(sizeof(struct net_device));
    if (!net_dev) {
        printk("rtl8139: OOM allocating net_device\n");
        kfree(priv);
        return -1;
    }
    memset(net_dev, 0, sizeof(*net_dev));
    strcpy(net_dev->name, "eth0");
    for (int i = 0; i < 6; i++) net_dev->mac[i] = inb(io_base + RTL_REG_MAC0 + i);
    net_dev->ops = &rtl8139_ops;
    net_dev->priv = priv;
    priv->net_dev = net_dev;
    rtl8139_net_dev = net_dev;

    uint8_t vector = 0x40;
    idt_register_irq_handler(vector, rtl8139_handler_wrapper);
    ioapic_set_redirection(pci_dev->irq, vector, 0);

    net_register_device(net_dev);
    return 0;
}

static struct pci_driver rtl8139_driver = {
    .drv = {
        .name = "rtl8139",
        .probe = rtl8139_probe,
    },
    .vendor_id = 0x10EC,
    .device_id = 0x8139,
    .class_code = 0x02,
    .subclass = 0x00,
};

void rtl8139_init(void)
{
    extern struct bus pci_bus;
    rtl8139_driver.drv.bus = &pci_bus;
    driver_register(&rtl8139_driver.drv);
}
