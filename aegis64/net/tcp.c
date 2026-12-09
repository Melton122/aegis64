#include <net/net.h>
#include <net/proto.h>
#include <net/tcp.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <mm/slab.h>
#include <lib/string.h>

#define TCP_MAX_CONNS 32

static struct tcp_conn connections[TCP_MAX_CONNS];
static spinlock_t tcp_lock = SPINLOCK_INIT;

static struct tcp_conn *tcp_find_conn(uint32_t src_ip, uint16_t src_port,
                                       uint32_t dst_ip, uint16_t dst_port)
{
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        if (connections[i].state != TCP_CLOSED &&
            connections[i].remote_ip == src_ip &&
            connections[i].remote_port == src_port &&
            connections[i].local_ip == dst_ip &&
            connections[i].local_port == dst_port) {
            return &connections[i];
        }
    }
    return NULL;
}

static struct tcp_conn *tcp_alloc_conn(void)
{
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        if (connections[i].state == TCP_CLOSED) {
            return &connections[i];
        }
    }
    return NULL;
}

static uint32_t tcp_generate_seq(void)
{
    static uint32_t seq = 1000;
    return seq++;
}

static uint16_t tcp_checksum(uint32_t src_ip, uint32_t dest_ip,
                              const void *tcp_data, size_t tcp_len)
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

    p = (uint16_t *)tcp_data;
    for (size_t i = 0; i < tcp_len / 2; i++) sum += p[i];
    if (tcp_len % 2) sum += (uint16_t)((uint8_t *)tcp_data)[tcp_len - 1];

    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)~sum;
}

static void tcp_send_packet(struct tcp_conn *conn, uint8_t flags,
                             const void *data, uint16_t data_len)
{
    uint8_t buffer[1500];
    struct ipv4_header *ip = (struct ipv4_header *)buffer;
    struct tcp_header *th = (struct tcp_header *)(buffer + sizeof(struct ipv4_header));

    size_t tcp_len = sizeof(struct tcp_header) + data_len;

    th->src_port = __builtin_bswap16(conn->local_port);
    th->dst_port = __builtin_bswap16(conn->remote_port);
    th->seq = __builtin_bswap32(conn->seq_nr);
    th->ack = __builtin_bswap32(conn->ack_nr);
    th->data_off = 0x50;
    th->flags = flags;
    th->window = __builtin_bswap16(8192);
    th->checksum = 0;
    th->urgent = 0;

    if (data_len > 0) {
        memcpy(buffer + sizeof(struct ipv4_header) + sizeof(struct tcp_header),
               data, data_len);
    }

    th->checksum = tcp_checksum(conn->local_ip, conn->remote_ip, th, tcp_len);

    ip->version_ihl = 0x45;
    ip->dscp_ecn = 0;
    ip->length = __builtin_bswap16(sizeof(struct ipv4_header) + tcp_len);
    ip->id = 0;
    ip->flags_fragment = 0;
    ip->ttl = 64;
    ip->protocol = IP_PROTO_TCP;
    ip->checksum = 0;
    ip->src_ip = conn->local_ip;
    ip->dest_ip = conn->remote_ip;
    ip->checksum = net_checksum(ip, sizeof(struct ipv4_header));

    struct net_device *dev = net_get_default();
    if (dev) {
        net_transmit(dev, NULL, ETHERTYPE_IPV4, buffer,
                     sizeof(struct ipv4_header) + tcp_len);
    }

    if (data_len > 0) conn->seq_nr += data_len;
}

static void tcp_send_syn_ack(struct tcp_conn *conn)
{
    conn->seq_nr = tcp_generate_seq();
    conn->ack_nr = conn->remote_seq + 1;
    tcp_send_packet(conn, TCP_FLAG_SYN | TCP_FLAG_ACK, NULL, 0);
    conn->seq_nr++;
    printk("tcp: sent SYN-ACK to %u.%u.%u.%u:%u\n",
           (conn->remote_ip >> 0) & 0xFF, (conn->remote_ip >> 8) & 0xFF,
           (conn->remote_ip >> 16) & 0xFF, (conn->remote_ip >> 24) & 0xFF,
           conn->remote_port);
}

static void tcp_send_ack(struct tcp_conn *conn)
{
    tcp_send_packet(conn, TCP_FLAG_ACK, NULL, 0);
}

static void tcp_send_fin(struct tcp_conn *conn)
{
    tcp_send_packet(conn, TCP_FLAG_FIN | TCP_FLAG_ACK, NULL, 0);
    conn->seq_nr++;
}

static void tcp_send_rst(struct tcp_conn *conn)
{
    tcp_send_packet(conn, TCP_FLAG_RST | TCP_FLAG_ACK, NULL, 0);
}

void tcp_init(void)
{
    memset(connections, 0, sizeof(connections));
    printk("tcp: transmission control protocol initialized (%d connection slots)\n",
           TCP_MAX_CONNS);
}

/* Receive data from a TCP connection into a user buffer */
int tcp_recv(int conn_idx, void *buf, size_t len)
{
    if (conn_idx < 0 || conn_idx >= TCP_MAX_CONNS) return -1;
    struct tcp_conn *conn = &connections[conn_idx];
    if (conn->state != TCP_ESTABLISHED) return 0;

    size_t available = conn->recv_count;
    if (available == 0) return 0;
    if (available > len) available = len;

    uint8_t *dst = (uint8_t *)buf;
    for (size_t i = 0; i < available; i++) {
        dst[i] = conn->recv_buf[conn->recv_tail];
        conn->recv_tail = (conn->recv_tail + 1) % TCP_BUF_SIZE;
    }
    conn->recv_count -= available;
    return (int)available;
}

/* Get connection index for a given socket fd */
int tcp_get_conn_idx(int fd)
{
    /* Simple linear scan - find any established connection */
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        if (connections[i].state == TCP_ESTABLISHED ||
            connections[i].state == TCP_SYN_RECEIVED)
            return i;
    }
    return -1;
}

/* Send data packet on a TCP connection (used by sock_send) */
int tcp_send_packet_raw(int conn_idx, const void *data, uint16_t data_len)
{
    if (conn_idx < 0 || conn_idx >= TCP_MAX_CONNS) return -1;
    struct tcp_conn *conn = &connections[conn_idx];
    if (conn->state != TCP_ESTABLISHED) return -1;

    spinlock_acquire(&tcp_lock);
    tcp_send_packet(conn, TCP_FLAG_ACK, data, data_len);
    spinlock_release(&tcp_lock);
    return data_len;
}

/* Initiate an active TCP connection (client-side) */
int tcp_connect(uint32_t remote_ip, uint16_t remote_port)
{
    struct net_device *dev = net_get_default();
    if (!dev) return -1;

    spinlock_acquire(&tcp_lock);

    struct tcp_conn *conn = tcp_alloc_conn();
    if (!conn) {
        spinlock_release(&tcp_lock);
        return -1;
    }

    conn->local_ip = dev->ip_addr;
    conn->local_port = 1024 + (tcp_generate_seq() % 64000);
    conn->remote_ip = remote_ip;
    conn->remote_port = remote_port;
    conn->seq_nr = tcp_generate_seq();
    conn->ack_nr = 0;
    conn->state = TCP_SYN_SENT;

    printk("tcp: connecting to %u.%u.%u.%u:%u from port %u\n",
           (remote_ip >> 0) & 0xFF, (remote_ip >> 8) & 0xFF,
           (remote_ip >> 16) & 0xFF, (remote_ip >> 24) & 0xFF,
           remote_port, conn->local_port);

    /* Send SYN */
    tcp_send_packet(conn, TCP_FLAG_SYN, NULL, 0);

    /* Find connection index for return value */
    int conn_idx = -1;
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        if (&connections[i] == conn) { conn_idx = i; break; }
    }

    spinlock_release(&tcp_lock);
    return conn_idx;
}

void tcp_receive(struct net_packet *pkt)
{
    if (pkt->len < sizeof(struct tcp_header)) return;
    struct tcp_header *th = (struct tcp_header *)pkt->data;
    uint16_t src_port = __builtin_bswap16(th->src_port);
    uint16_t dst_port = __builtin_bswap16(th->dst_port);
    uint32_t seq = __builtin_bswap32(th->seq);
    uint32_t ack = __builtin_bswap32(th->ack);
    uint8_t flags = th->flags;

    spinlock_acquire(&tcp_lock);

    struct tcp_conn *conn = tcp_find_conn(pkt->src_ip, src_port, pkt->dest_ip, dst_port);

    if (flags & TCP_FLAG_SYN) {
        /* Incoming connection request */
        if (!conn) {
            conn = tcp_alloc_conn();
            if (!conn) {
                printk("tcp: no free connection slots\n");
                spinlock_release(&tcp_lock);
                return;
            }
            conn->local_ip = pkt->dest_ip;
            conn->local_port = dst_port;
            conn->remote_ip = pkt->src_ip;
            conn->remote_port = src_port;
            conn->remote_seq = seq;
            conn->state = TCP_SYN_RECEIVED;
            tcp_send_syn_ack(conn);
        }
        spinlock_release(&tcp_lock);
        return;
    }

    if (!conn) {
        spinlock_release(&tcp_lock);
        return;
    }

    conn->remote_seq = seq;

    switch (conn->state) {
    case TCP_SYN_SENT:
        /* Received SYN-ACK in response to our SYN */
        if ((flags & TCP_FLAG_SYN) && (flags & TCP_FLAG_ACK)) {
            conn->ack_nr = seq + 1;
            conn->remote_seq = seq;
            conn->state = TCP_ESTABLISHED;
            tcp_send_ack(conn);
            printk("tcp: connection established to %u.%u.%u.%u:%u\n",
                   (conn->remote_ip >> 0) & 0xFF, (conn->remote_ip >> 8) & 0xFF,
                   (conn->remote_ip >> 16) & 0xFF, (conn->remote_ip >> 24) & 0xFF,
                   conn->remote_port);
        }
        break;

    case TCP_SYN_RECEIVED:
        if (flags & TCP_FLAG_ACK) {
            conn->ack_nr = seq + 1;
            conn->state = TCP_ESTABLISHED;
            printk("tcp: connection established with %u.%u.%u.%u:%u\n",
                   (conn->remote_ip >> 0) & 0xFF, (conn->remote_ip >> 8) & 0xFF,
                   (conn->remote_ip >> 16) & 0xFF, (conn->remote_ip >> 24) & 0xFF,
                   conn->remote_port);
        }
        break;

    case TCP_ESTABLISHED: {
        uint8_t data_off = (th->data_off >> 4) * 4;
        uint16_t tcp_len = __builtin_bswap16(pkt->len);
        uint16_t payload_len = (tcp_len > data_off) ? tcp_len - data_off : 0;

        if (payload_len > 0) {
            /* Store data in receive buffer */
            const uint8_t *payload = pkt->data + data_off;
            for (uint16_t i = 0; i < payload_len; i++) {
                if (conn->recv_count < TCP_BUF_SIZE) {
                    conn->recv_buf[conn->recv_head] = payload[i];
                    conn->recv_head = (conn->recv_head + 1) % TCP_BUF_SIZE;
                    conn->recv_count++;
                }
            }
            conn->ack_nr = seq + payload_len;
            tcp_send_ack(conn);
        }

        if (flags & TCP_FLAG_FIN) {
            conn->ack_nr = seq + 1;
            conn->state = TCP_CLOSE_WAIT;
            tcp_send_ack(conn);
            tcp_send_fin(conn);
            conn->state = TCP_LAST_ACK;
        }
        break;
    }

    case TCP_CLOSE_WAIT:
        if (flags & TCP_FLAG_ACK) {
            conn->state = TCP_CLOSED;
            memset(conn, 0, sizeof(*conn));
        }
        break;

    case TCP_LAST_ACK:
        if (flags & TCP_FLAG_ACK) {
            conn->state = TCP_CLOSED;
            memset(conn, 0, sizeof(*conn));
        }
        break;

    case TCP_FIN_WAIT1:
        if (flags & TCP_FLAG_ACK) {
            conn->state = TCP_FIN_WAIT2;
        }
        if (flags & TCP_FLAG_FIN) {
            conn->ack_nr = seq + 1;
            tcp_send_ack(conn);
            conn->state = TCP_CLOSED;
            memset(conn, 0, sizeof(*conn));
        }
        break;

    case TCP_FIN_WAIT2:
        if (flags & TCP_FLAG_FIN) {
            conn->ack_nr = seq + 1;
            tcp_send_ack(conn);
            conn->state = TCP_CLOSED;
            memset(conn, 0, sizeof(*conn));
        }
        break;

    default:
        break;
    }

    spinlock_release(&tcp_lock);
}
