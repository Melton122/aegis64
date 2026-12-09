#ifndef AEGIS64_NET_SOCKET_H
#define AEGIS64_NET_SOCKET_H

#include <kernel/types.h>

/* Address families */
#define AF_INET   2
#define AF_INET6  10

/* Socket types */
#define SOCK_STREAM 1
#define SOCK_DGRAM  2

/* Socket states */
#define SS_UNCONNECTED 0
#define SS_LISTENING   1
#define SS_CONNECTING  2
#define SS_ESTABLISHED 3
#define SS_CLOSING     4

struct socket {
    int fd;
    int domain;
    int type;
    int protocol;
    int state;
    int bound;
    int listening;
    uint32_t local_addr;
    uint16_t local_port;
    uint32_t remote_addr;
    uint16_t remote_port;
};

void socket_init(void);
int sock_create(int domain, int type, int protocol);
int sock_bind(int fd, uint32_t addr, uint16_t port);
int sock_listen(int fd, int backlog);
int sock_accept(int fd, uint32_t *remote_addr, uint16_t *remote_port);
int sock_connect(int fd, uint32_t addr, uint16_t port);
int sock_send(int fd, const void *buf, size_t len, int flags);
int sock_recv(int fd, void *buf, size_t len, int flags);
int sock_close(int fd);

#endif
