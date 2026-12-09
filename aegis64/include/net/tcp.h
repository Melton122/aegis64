#ifndef AEGIS64_NET_TCP_H
#define AEGIS64_NET_TCP_H

#include <kernel/types.h>
#include <net/net.h>
#include <net/proto.h>

struct net_packet;

enum tcp_state {
    TCP_CLOSED,
    TCP_LISTEN,
    TCP_SYN_SENT,
    TCP_SYN_RECEIVED,
    TCP_ESTABLISHED,
    TCP_FIN_WAIT1,
    TCP_FIN_WAIT2,
    TCP_CLOSE_WAIT,
    TCP_CLOSING,
    TCP_LAST_ACK,
    TCP_TIME_WAIT,
};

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

#define TCP_BUF_SIZE 16384

struct tcp_conn {
    uint32_t local_ip;
    uint32_t remote_ip;
    uint16_t local_port;
    uint16_t remote_port;
    enum tcp_state state;
    uint32_t seq_nr;
    uint32_t ack_nr;
    uint32_t remote_seq;
    /* Receive buffer */
    uint8_t recv_buf[TCP_BUF_SIZE];
    uint32_t recv_head;
    uint32_t recv_tail;
    uint32_t recv_count;
};

void tcp_init(void);
void tcp_receive(struct net_packet *pkt);

#endif
