#ifndef AEGIS64_NET_TCP_H
#define AEGIS64_NET_TCP_H

#include <kernel/types.h>
#include <net/net.h>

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

struct tcp_conn {
    uint32_t local_ip;
    uint32_t remote_ip;
    uint16_t local_port;
    uint16_t remote_port;
    enum tcp_state state;
    uint32_t seq_nr;
    uint32_t ack_nr;
};

void tcp_init(void);
void tcp_receive(struct net_packet *pkt);

#endif
