#ifndef AEGIS64_NET_NET_H
#define AEGIS64_NET_NET_H

#include <kernel/types.h>
#include <lib/list.h>

struct net_device;

struct net_device_ops {
    int (*transmit)(struct net_device *dev, const void *data, size_t len);
    int (*open)(struct net_device *dev);
    int (*stop)(struct net_device *dev);
};

struct net_device {
    char name[16];
    uint8_t mac[6];
    uint32_t ip_addr;
    uint32_t subnet_mask;
    uint32_t gateway;
    
    const struct net_device_ops *ops;
    void *priv;
    
    struct list_head node;
};

void net_init(void);
void net_register_device(struct net_device *dev);
struct net_device *net_get_default(void);

/* Packet reception entry point (called by drivers) */
void net_receive(struct net_device *dev, const void *data, size_t len);
uint16_t net_checksum(const void *data, size_t len);
int net_transmit(struct net_device *dev, const uint8_t *dest_mac, uint16_t ethertype, const void *data, size_t len);

/* Ethernet Frame Structure */
struct eth_header {
    uint8_t dest[6];
    uint8_t src[6];
    uint16_t ethertype;
} __attribute__((packed));

#define ETHERTYPE_ARP  0x0806
#define ETHERTYPE_IPV4 0x0800

struct net_packet {
    struct net_device *dev;
    uint8_t src_mac[6];
    uint32_t src_ip;
    uint32_t dest_ip;
    uint8_t *data;
    size_t len;
};

#endif
