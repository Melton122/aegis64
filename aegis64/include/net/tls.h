#ifndef AEGIS64_NET_TLS_H
#define AEGIS64_NET_TLS_H

#include <kernel/types.h>

void tls_init(void);
int tls_connect(int fd, const char *hostname, uint16_t port);
int tls_send(int fd, const void *buf, size_t len);
int tls_recv(int fd, void *buf, size_t len);
int tls_close(int fd);
int tls_get_state(int fd);

#endif
