#include <net/net.h>
#include <net/proto.h>
#include <net/tcp.h>
#include <net/socket.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <mm/slab.h>
#include <lib/string.h>

#define MAX_SOCKETS 64

static struct socket sockets[MAX_SOCKETS];
static spinlock_t socket_lock = SPINLOCK_INIT;

static struct socket *alloc_socket(void)
{
    for (int i = 0; i < MAX_SOCKETS; i++) {
        if (sockets[i].state == SS_UNCONNECTED) {
            return &sockets[i];
        }
    }
    return NULL;
}

void socket_init(void)
{
    memset(sockets, 0, sizeof(sockets));
    for (int i = 0; i < MAX_SOCKETS; i++) {
        sockets[i].fd = -1;
        sockets[i].state = SS_UNCONNECTED;
    }
    printk("socket: initialized (%d slots)\n", MAX_SOCKETS);
}

int sock_create(int domain, int type, int protocol)
{
    if (domain != AF_INET) return -1;
    if (type != SOCK_STREAM && type != SOCK_DGRAM) return -1;

    spinlock_acquire(&socket_lock);
    struct socket *sock = alloc_socket();
    if (!sock) {
        spinlock_release(&socket_lock);
        return -1;
    }

    sock->domain = domain;
    sock->type = type;
    sock->protocol = protocol;
    sock->state = SS_UNCONNECTED;
    sock->bound = 0;
    sock->listening = 0;

    /* Allocate an fd for this socket */
    static int next_fd = 3; /* 0=stdin, 1=stdout, 2=stderr */
    sock->fd = next_fd++;

    spinlock_release(&socket_lock);
    return sock->fd;
}

static struct socket *find_by_fd(int fd)
{
    for (int i = 0; i < MAX_SOCKETS; i++) {
        if (sockets[i].fd == fd) return &sockets[i];
    }
    return NULL;
}

int sock_bind(int fd, uint32_t addr, uint16_t port)
{
    struct socket *sock = find_by_fd(fd);
    if (!sock) return -1;

    spinlock_acquire(&socket_lock);
    sock->local_addr = addr;
    sock->local_port = port;
    sock->bound = 1;
    spinlock_release(&socket_lock);

    printk("socket: bound fd=%d to %u.%u.%u.%u:%u\n", fd,
           (addr >> 0) & 0xFF, (addr >> 8) & 0xFF,
           (addr >> 16) & 0xFF, (addr >> 24) & 0xFF, port);
    return 0;
}

int sock_listen(int fd, int backlog)
{
    struct socket *sock = find_by_fd(fd);
    if (!sock || !sock->bound) return -1;

    (void)backlog;
    spinlock_acquire(&socket_lock);
    sock->listening = 1;
    sock->state = SS_LISTENING;
    spinlock_release(&socket_lock);

    printk("socket: fd=%d listening on port %u\n", fd, sock->local_port);
    return 0;
}

int sock_accept(int fd, uint32_t *remote_addr, uint16_t *remote_port)
{
    struct socket *sock = find_by_fd(fd);
    if (!sock || !sock->listening) return -1;

    /* Create a new socket for the accepted connection */
    spinlock_acquire(&socket_lock);
    struct socket *new_sock = alloc_socket();
    if (!new_sock) {
        spinlock_release(&socket_lock);
        return -1;
    }

    static int next_fd = 100;
    new_sock->fd = next_fd++;
    new_sock->domain = sock->domain;
    new_sock->type = sock->type;
    new_sock->state = SS_ESTABLISHED;

    if (remote_addr) *remote_addr = new_sock->remote_addr;
    if (remote_port) *remote_port = new_sock->remote_port;
    spinlock_release(&socket_lock);

    return new_sock->fd;
}

int sock_connect(int fd, uint32_t addr, uint16_t port)
{
    struct socket *sock = find_by_fd(fd);
    if (!sock) return -1;

    spinlock_acquire(&socket_lock);
    sock->remote_addr = addr;
    sock->remote_port = port;
    sock->state = SS_CONNECTING;
    spinlock_release(&socket_lock);

    /* Initiate TCP handshake */
    extern int tcp_connect(uint32_t remote_ip, uint16_t remote_port);
    int conn_idx = tcp_connect(addr, port);
    if (conn_idx < 0) {
        sock->state = SS_UNCONNECTED;
        return -1;
    }

    spinlock_acquire(&socket_lock);
    sock->state = SS_ESTABLISHED;
    spinlock_release(&socket_lock);

    printk("socket: fd=%d connected to %u.%u.%u.%u:%u (conn=%d)\n", fd,
           (addr >> 0) & 0xFF, (addr >> 8) & 0xFF,
           (addr >> 16) & 0xFF, (addr >> 24) & 0xFF, port, conn_idx);
    return 0;
}

int sock_send(int fd, const void *buf, size_t len, int flags)
{
    struct socket *sock = find_by_fd(fd);
    if (!sock) return -1;

    if (sock->state != SS_ESTABLISHED && sock->state != SS_CONNECTING)
        return -1;

    (void)flags;

    if (sock->type == SOCK_STREAM) {
        /* Find the TCP connection for this socket */
        extern int tcp_get_conn_idx(int fd);
        extern int tcp_send_packet_raw(int conn_idx, const void *data, uint16_t data_len);
        int conn_idx = tcp_get_conn_idx(fd);
        if (conn_idx >= 0) {
            return tcp_send_packet_raw(conn_idx, buf, (uint16_t)len);
        }

        /* Fallback: direct packet construction */
        struct net_device *dev = net_get_default();
        if (!dev) return -1;

        uint8_t buffer[1500];
        struct ipv4_header *ip = (struct ipv4_header *)buffer;
        struct tcp_header *th = (struct tcp_header *)(buffer + sizeof(struct ipv4_header));
        uint8_t *data = buffer + sizeof(struct ipv4_header) + sizeof(struct tcp_header);

        size_t tcp_len = sizeof(struct tcp_header) + len;
        size_t total_len = sizeof(struct ipv4_header) + tcp_len;

        th->src_port = __builtin_bswap16(sock->local_port);
        th->dst_port = __builtin_bswap16(sock->remote_port);
        th->seq = __builtin_bswap32(1000);
        th->ack = __builtin_bswap32(0);
        th->data_off = 0x50;
        th->flags = TCP_FLAG_ACK;
        th->window = __builtin_bswap16(8192);
        th->checksum = 0;
        th->urgent = 0;

        memcpy(data, buf, len);

        uint32_t sum = 0;
        uint16_t *p;
        struct {
            uint32_t src_ip;
            uint32_t dest_ip;
            uint8_t zero;
            uint8_t protocol;
            uint16_t tcp_len;
        } __attribute__((packed)) pseudo;

        pseudo.src_ip = sock->local_addr;
        pseudo.dest_ip = sock->remote_addr;
        pseudo.zero = 0;
        pseudo.protocol = 6;
        pseudo.tcp_len = __builtin_bswap16((uint16_t)tcp_len);

        p = (uint16_t *)&pseudo;
        for (size_t i = 0; i < sizeof(pseudo) / 2; i++) sum += p[i];
        p = (uint16_t *)th;
        for (size_t i = 0; i < tcp_len / 2; i++) sum += p[i];
        while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
        th->checksum = (uint16_t)~sum;

        ip->version_ihl = 0x45;
        ip->length = __builtin_bswap16(total_len);
        ip->ttl = 64;
        ip->protocol = 6;
        ip->src_ip = sock->local_addr;
        ip->dest_ip = sock->remote_addr;
        ip->checksum = net_checksum(ip, sizeof(struct ipv4_header));

        net_transmit(dev, NULL, ETHERTYPE_IPV4, buffer, total_len);
        return (int)len;
    }

    return -1;
}

int sock_recv(int fd, void *buf, size_t len, int flags)
{
    struct socket *sock = find_by_fd(fd);
    if (!sock) return -1;
    (void)flags;

    /* Try TCP receive */
    extern int tcp_get_conn_idx(int fd);
    extern int tcp_recv(int conn_idx, void *buf, size_t len);
    int conn_idx = tcp_get_conn_idx(fd);
    if (conn_idx >= 0) {
        return tcp_recv(conn_idx, buf, len);
    }

    return 0;
}

int sock_close(int fd)
{
    struct socket *sock = find_by_fd(fd);
    if (!sock) return -1;

    spinlock_acquire(&socket_lock);
    sock->state = SS_UNCONNECTED;
    sock->fd = -1;
    spinlock_release(&socket_lock);

    return 0;
}
