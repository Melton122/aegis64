#include <net/net.h>
#include <net/tcp.h>
#include <net/proto.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <lib/string.h>

static struct list_head devices = LIST_HEAD_INIT(devices);
static spinlock_t net_lock = SPINLOCK_INIT;
static struct net_device *default_dev = NULL;

#define MY_IP 0x0F02000A /* 10.0.2.15 in little endian? No, network order. 
                            10.0.2.15 = 0x0A 0x00 0x02 0x0F */
static const uint32_t my_ip = 0x0F02000A;

int net_transmit(struct net_device *dev, const uint8_t *dest_mac, uint16_t ethertype, const void *data, size_t len)
{
    uint8_t buffer[2048];
    struct eth_header *eth = (struct eth_header *)buffer;
    
    memcpy(eth->dest, dest_mac, 6);
    memcpy(eth->src, dev->mac, 6);
    eth->ethertype = __builtin_bswap16(ethertype);
    
    memcpy(buffer + sizeof(struct eth_header), data, len);
    
    if (dev->ops && dev->ops->transmit) {
        return dev->ops->transmit(dev, buffer, len + sizeof(struct eth_header));
    }
    return -1;
}

static void handle_arp(struct net_device *dev, const void *data, size_t len)
{
    if (len < sizeof(struct arp_packet)) return;
    struct arp_packet *arp = (struct arp_packet *)data;
    
    if (__builtin_bswap16(arp->opcode) == ARP_OP_REQUEST) {
        if (arp->dest_ip == my_ip) {
            struct arp_packet reply;
            reply.hw_type = arp->hw_type;
            reply.proto_type = arp->proto_type;
            reply.hw_addr_len = 6;
            reply.proto_addr_len = 4;
            reply.opcode = __builtin_bswap16(ARP_OP_REPLY);
            memcpy(reply.src_mac, dev->mac, 6);
            reply.src_ip = my_ip;
            memcpy(reply.dest_mac, arp->src_mac, 6);
            reply.dest_ip = arp->src_ip;
            
            net_transmit(dev, arp->src_mac, ETHERTYPE_ARP, &reply, sizeof(reply));
            printk("net: sent ARP reply to %u.%u.%u.%u\n",
                   (arp->src_ip >> 0) & 0xFF, (arp->src_ip >> 8) & 0xFF,
                   (arp->src_ip >> 16) & 0xFF, (arp->src_ip >> 24) & 0xFF);
        }
    }
}

uint16_t net_checksum(const void *data, size_t len)
{
    const uint16_t *buf = data;
    uint32_t sum = 0;
    while (len > 1) {
        sum += *buf++;
        len -= 2;
    }
    if (len) sum += *(uint8_t *)buf;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)~sum;
}

static void handle_icmp(struct net_device *dev, const uint8_t *dest_mac, struct ipv4_header *ip, const void *data, size_t len)
{
    if (len < sizeof(struct icmp_header)) return;
    struct icmp_header *icmp = (struct icmp_header *)data;
    
    if (icmp->type == ICMP_TYPE_ECHO_REQUEST) {
        /* Send Echo Reply */
        uint8_t buffer[1024];
        struct ipv4_header *reply_ip = (struct ipv4_header *)buffer;
        struct icmp_header *reply_icmp = (struct icmp_header *)(buffer + sizeof(struct ipv4_header));
        
        size_t icmp_len = len;
        if (icmp_len > 1024 - sizeof(struct ipv4_header))
            icmp_len = 1024 - sizeof(struct ipv4_header);

        memcpy(reply_icmp, icmp, icmp_len);
        reply_icmp->type = ICMP_TYPE_ECHO_REPLY;
        reply_icmp->checksum = 0;
        reply_icmp->checksum = net_checksum(reply_icmp, icmp_len);
        
        reply_ip->version_ihl = 0x45;
        reply_ip->dscp_ecn = 0;
        reply_ip->length = __builtin_bswap16(sizeof(struct ipv4_header) + icmp_len);
        reply_ip->id = 0;
        reply_ip->flags_fragment = 0;
        reply_ip->ttl = 64;
        reply_ip->protocol = IP_PROTO_ICMP;
        reply_ip->checksum = 0;
        reply_ip->src_ip = my_ip;
        reply_ip->dest_ip = ip->src_ip;
        reply_ip->checksum = net_checksum(reply_ip, sizeof(struct ipv4_header));
        
        net_transmit(dev, dest_mac, ETHERTYPE_IPV4, buffer, sizeof(struct ipv4_header) + icmp_len);
        printk("net: sent ICMP echo reply to %u.%u.%u.%u\n",
               (ip->src_ip >> 0) & 0xFF, (ip->src_ip >> 8) & 0xFF,
               (ip->src_ip >> 16) & 0xFF, (ip->src_ip >> 24) & 0xFF);
    }
}

static void handle_ipv4(struct net_device *dev, const uint8_t *src_mac, const void *data, size_t len)
{
    if (len < sizeof(struct ipv4_header)) return;
    struct ipv4_header *ip = (struct ipv4_header *)data;

    if (ip->dest_ip != my_ip) return;

    size_t header_len = (ip->version_ihl & 0x0F) * 4;
    const void *payload = (const uint8_t *)data + header_len;
    size_t payload_len = len - header_len;

    if (ip->protocol == IP_PROTO_ICMP) {
        handle_icmp(dev, src_mac, ip, payload, payload_len);
    } else if (ip->protocol == IP_PROTO_TCP) {
        struct net_packet pkt;
        pkt.dev = dev;
        memcpy(pkt.src_mac, src_mac, 6);
        pkt.src_ip = ip->src_ip;
        pkt.dest_ip = ip->dest_ip;
        pkt.data = (uint8_t *)payload;
        pkt.len = payload_len;
        tcp_receive(&pkt);
    }
}

void net_init(void)
{
    printk("net: network subsystem initialized\n");
}

void net_register_device(struct net_device *dev)
{
    spinlock_acquire(&net_lock);
    list_add_tail(&dev->node, &devices);
    if (!default_dev) default_dev = dev;
    spinlock_release(&net_lock);
    
    printk("net: registered device %s, MAC %02x:%02x:%02x:%02x:%02x:%02x\n",
           dev->name, dev->mac[0], dev->mac[1], dev->mac[2],
           dev->mac[3], dev->mac[4], dev->mac[5]);
}

struct net_device *net_get_default(void)
{
    return default_dev;
}

void net_receive(struct net_device *dev, const void *data, size_t len)
{
    if (len < sizeof(struct eth_header)) return;
    
    struct eth_header *eth = (struct eth_header *)data;
    uint16_t type = (eth->ethertype << 8) | (eth->ethertype >> 8); /* Swap to host order if big endian */
    /* Actually x86 is little endian, but network is big endian. */
    type = __builtin_bswap16(eth->ethertype);

    const void *payload = (const uint8_t *)data + sizeof(struct eth_header);
    size_t payload_len = len - sizeof(struct eth_header);

    if (type == ETHERTYPE_ARP) {
        handle_arp(dev, payload, payload_len);
    } else if (type == ETHERTYPE_IPV4) {
        handle_ipv4(dev, eth->src, payload, payload_len);
    }
}
