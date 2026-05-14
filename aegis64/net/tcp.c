#include <net/net.h>
#include <net/proto.h>
#include <net/tcp.h>
#include <kernel/printk.h>
#include <mm/slab.h>
#include <lib/string.h>

struct tcp_header {
    uint16_t src_port;
    uint16_t dst_port;
    uint32_t seq;
    uint32_t ack;
    uint8_t  data_off;
    uint8_t  flags;
    uint16_t window;
    uint16_t checksum;
    uint16_t urgent;
} __attribute__((packed));

#define TCP_FLAG_FIN 0x01
#define TCP_FLAG_SYN 0x02
#define TCP_FLAG_RST 0x04
#define TCP_FLAG_PSH 0x08
#define TCP_FLAG_ACK 0x10

void tcp_init(void)
{
    printk("tcp: transmission control protocol initialized\n");
}

static uint16_t tcp_checksum(uint32_t src_ip, uint32_t dest_ip, struct tcp_header *th, size_t tcp_len)
{
    struct {
        uint32_t src_ip;
        uint32_t dest_ip;
        uint8_t zero;
        uint8_t protocol;
        uint16_t tcp_len;
    } __attribute__((packed)) pseudo;

    pseudo.src_ip = src_ip;
    pseudo.dest_ip = dest_ip;
    pseudo.zero = 0;
    pseudo.protocol = IP_PROTO_TCP;
    pseudo.tcp_len = __builtin_bswap16((uint16_t)tcp_len);

    uint32_t sum = 0;
    uint16_t *p = (uint16_t *)&pseudo;
    for (size_t i = 0; i < sizeof(pseudo) / 2; i++) sum += p[i];

    p = (uint16_t *)th;
    for (size_t i = 0; i < tcp_len / 2; i++) sum += p[i];
    if (tcp_len % 2) sum += (uint16_t)((uint8_t *)th)[tcp_len - 1];

    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)~sum;
}

void tcp_send_syn_ack(struct net_packet *pkt, struct tcp_header *th)
{
    uint8_t buffer[1024];
    struct ipv4_header *ip = (struct ipv4_header *)buffer;
    struct tcp_header *reply = (struct tcp_header *)(buffer + sizeof(struct ipv4_header));
    
    size_t tcp_len = sizeof(struct tcp_header);
    
    reply->src_port = th->dst_port;
    reply->dst_port = th->src_port;
    reply->seq = 0;
    reply->ack = __builtin_bswap32(__builtin_bswap32(th->seq) + 1);
    reply->data_off = 0x50; /* 20 bytes */
    reply->flags = TCP_FLAG_SYN | TCP_FLAG_ACK;
    reply->window = __builtin_bswap16(8192);
    reply->checksum = 0;
    reply->urgent = 0;
    reply->checksum = tcp_checksum(pkt->dest_ip, pkt->src_ip, reply, tcp_len);

    ip->version_ihl = 0x45;
    ip->dscp_ecn = 0;
    ip->length = __builtin_bswap16(sizeof(struct ipv4_header) + tcp_len);
    ip->id = 0;
    ip->flags_fragment = 0;
    ip->ttl = 64;
    ip->protocol = IP_PROTO_TCP;
    ip->checksum = 0;
    ip->src_ip = pkt->dest_ip;
    ip->dest_ip = pkt->src_ip;
    ip->checksum = net_checksum(ip, sizeof(struct ipv4_header));

    net_transmit(pkt->dev, pkt->src_mac, ETHERTYPE_IPV4, buffer, sizeof(struct ipv4_header) + tcp_len);

    printk("tcp: sent SYN-ACK to %u.%u.%u.%u:%u\n",
           (pkt->src_ip >> 0) & 0xFF, (pkt->src_ip >> 8) & 0xFF,
           (pkt->src_ip >> 16) & 0xFF, (pkt->src_ip >> 24) & 0xFF,
           __builtin_bswap16(th->src_port));
}

void tcp_receive(struct net_packet *pkt)
{
    if (pkt->len < sizeof(struct tcp_header)) return;
    struct tcp_header *th = (struct tcp_header *)pkt->data;
    uint16_t src_port = __builtin_bswap16(th->src_port);
    uint16_t dst_port = __builtin_bswap16(th->dst_port);
    
    if (th->flags & TCP_FLAG_SYN) {
        printk("tcp: received SYN from %u.%u.%u.%u:%u to port %u\n",
               (pkt->src_ip >> 0) & 0xFF, (pkt->src_ip >> 8) & 0xFF,
               (pkt->src_ip >> 16) & 0xFF, (pkt->src_ip >> 24) & 0xFF,
               src_port, dst_port);
        
        tcp_send_syn_ack(pkt, th);
    }
}
