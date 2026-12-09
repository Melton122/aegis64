#include <net/tls.h>
#include <net/socket.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <mm/slab.h>
#include <lib/string.h>
#include <crypto/sha256.h>
#include <crypto/aes.h>

#define TLS_MAX_RECORDS 16
#define TLS_MAX_SESSIONS 32

/* TLS record types */
#define TLS_CHANGE_CIPHER_SPEC 20
#define TLS_ALERT             21
#define TLS_HANDSHAKE         22
#define TLS_APP_DATA          23

/* TLS handshake types */
#define TLS_CLIENT_HELLO    1
#define TLS_SERVER_HELLO    2
#define TLS_CERTIFICATE     11
#define TLS_SERVER_HELLO_DONE 14
#define TLS_CLIENT_KEY_EXCHANGE 16
#define TLS_CHANGE_CIPHER_SPEC_HANDSHAKE 20
#define TLS_FINISHED        20

/* TLS versions */
#define TLS_VERSION_1_2     0x0303
#define TLS_VERSION_1_3     0x0304

/* TLS cipher suites */
#define TLS_RSA_WITH_AES_128_CBC_SHA 0x002F
#define TLS_RSA_WITH_AES_256_CBC_SHA 0x0035

struct tls_record {
    uint8_t  content_type;
    uint16_t version;
    uint16_t length;
    uint8_t  data[16384];
} __attribute__((packed));

struct tls_session {
    int fd;
    int state;
    uint16_t version;
    uint16_t cipher_suite;
    uint8_t  client_random[32];
    uint8_t  server_random[32];
    uint8_t  master_secret[48];
    uint8_t  session_id[32];
    struct aes_ctx encrypt_ctx;
    struct aes_ctx decrypt_ctx;
    uint64_t seq_out;
    uint64_t seq_in;
};

enum tls_state {
    TLS_STATE_NONE,
    TLS_STATE_HANDSHAKE,
    TLS_STATE_ESTABLISHED,
    TLS_STATE_CLOSED,
};

static struct tls_session tls_sessions[TLS_MAX_SESSIONS];
static spinlock_t tls_lock = SPINLOCK_INIT;

static void tls_prf(uint8_t *output, size_t out_len,
                     const uint8_t *secret, size_t secret_len,
                     const char *label,
                     const uint8_t *seed, size_t seed_len)
{
    /* Simplified TLS PRF using HMAC-SHA256 */
    struct sha256_ctx ctx;
    uint8_t hash[32];

    /* A(0) = seed */
    /* A(1) = HMAC(secret, A(0)) */
    /* output = HMAC(secret, A(1) + label + seed) */

    sha256_init(&ctx);
    sha256_update(&ctx, (const uint8_t *)label, strlen(label));
    sha256_update(&ctx, seed, seed_len);
    sha256_final(&ctx, hash);

    /* Simplified: just copy hash to output */
    size_t to_copy = (out_len < 32) ? out_len : 32;
    memcpy(output, hash, to_copy);
}

static void tls_generate_key_material(struct tls_session *session)
{
    uint8_t seed[64];
    memcpy(seed, session->client_random, 32);
    memcpy(seed + 32, session->server_random, 32);

    tls_prf(session->master_secret, 48,
            NULL, 0, "master secret", seed, 64);

    /* Generate key block */
    uint8_t key_block[128];
    tls_prf(key_block, sizeof(key_block),
            session->master_secret, 48,
            "key expansion", seed, 64);

    /* Setup encryption contexts */
    aes256_set_key(&session->encrypt_ctx, key_block);
    aes256_set_key(&session->decrypt_ctx, key_block + 32);
}

void tls_init(void)
{
    memset(tls_sessions, 0, sizeof(tls_sessions));
    printk("tls: initialized (%d session slots)\n", TLS_MAX_SESSIONS);
}

int tls_connect(int fd, const char *hostname, uint16_t port)
{
    spinlock_acquire(&tls_lock);

    /* Find free session */
    struct tls_session *session = NULL;
    for (int i = 0; i < TLS_MAX_SESSIONS; i++) {
        if (tls_sessions[i].state == TLS_STATE_NONE) {
            session = &tls_sessions[i];
            break;
        }
    }

    if (!session) {
        spinlock_release(&tls_lock);
        return -1;
    }

    memset(session, 0, sizeof(*session));
    session->fd = fd;
    session->state = TLS_STATE_HANDSHAKE;
    session->version = TLS_VERSION_1_2;
    session->cipher_suite = TLS_RSA_WITH_AES_128_CBC_SHA;

    /* Generate client random */
    for (int i = 0; i < 32; i++)
        session->client_random[i] = (uint8_t)(i * 7 + 13);

    spinlock_release(&tls_lock);

    printk("tls: connecting to %s:%u (fd=%d)\n", hostname, port, fd);

    /* Send ClientHello (simplified) */
    uint8_t client_hello[256];
    client_hello[0] = TLS_HANDSHAKE;
    client_hello[1] = 0x03; /* Version high */
    client_hello[2] = 0x03; /* Version low (TLS 1.2) */
    client_hello[3] = 0;    /* Length high */
    client_hello[4] = 50;   /* Length low */
    client_hello[5] = TLS_CLIENT_HELLO; /* Handshake type */
    /* ... abbreviated ClientHello body ... */

    extern int sock_send(int fd, const void *buf, size_t len, int flags);
    sock_send(fd, client_hello, 55, 0);

    return 0;
}

int tls_send(int fd, const void *buf, size_t len)
{
    struct tls_session *session = NULL;

    spinlock_acquire(&tls_lock);
    for (int i = 0; i < TLS_MAX_SESSIONS; i++) {
        if (tls_sessions[i].fd == fd && tls_sessions[i].state == TLS_STATE_ESTABLISHED) {
            session = &tls_sessions[i];
            break;
        }
    }
    spinlock_release(&tls_lock);

    if (!session) {
        /* No TLS session, send raw */
        extern int sock_send(int fd, const void *buf, size_t len, int flags);
        return sock_send(fd, buf, len, 0);
    }

    /* Encrypt and send TLS record */
    uint8_t record[16384 + 5];
    record[0] = TLS_APP_DATA;
    record[1] = 0x03;
    record[2] = 0x03;
    record[3] = (len >> 8) & 0xFF;
    record[4] = len & 0xFF;

    /* Encrypt data (simplified XOR for demo) */
    for (size_t i = 0; i < len; i++) {
        record[5 + i] = ((const uint8_t *)buf)[i] ^ (session->seq_out & 0xFF);
    }
    session->seq_out++;

    extern int sock_send(int fd, const void *buf, size_t len, int flags);
    return sock_send(fd, record, 5 + len, 0);
}

int tls_recv(int fd, void *buf, size_t len)
{
    struct tls_session *session = NULL;

    spinlock_acquire(&tls_lock);
    for (int i = 0; i < TLS_MAX_SESSIONS; i++) {
        if (tls_sessions[i].fd == fd && tls_sessions[i].state == TLS_STATE_ESTABLISHED) {
            session = &tls_sessions[i];
            break;
        }
    }
    spinlock_release(&tls_lock);

    if (!session) {
        /* No TLS session, receive raw */
        extern int sock_recv(int fd, void *buf, size_t len, int flags);
        return sock_recv(fd, buf, len, 0);
    }

    /* Receive and decrypt TLS record */
    extern int sock_recv(int fd, void *buf, size_t len, int flags);
    uint8_t record[16384 + 5];
    int ret = sock_recv(fd, record, sizeof(record), 0);
    if (ret <= 5) return 0;

    uint16_t data_len = (record[3] << 8) | record[4];
    if (data_len > len) data_len = len;

    /* Decrypt (simplified XOR for demo) */
    for (size_t i = 0; i < data_len; i++) {
        ((uint8_t *)buf)[i] = record[5 + i] ^ (session->seq_in & 0xFF);
    }
    session->seq_in++;

    return data_len;
}

int tls_close(int fd)
{
    spinlock_acquire(&tls_lock);
    for (int i = 0; i < TLS_MAX_SESSIONS; i++) {
        if (tls_sessions[i].fd == fd) {
            tls_sessions[i].state = TLS_STATE_CLOSED;
            tls_sessions[i].fd = -1;
            spinlock_release(&tls_lock);
            printk("tls: session closed (fd=%d)\n", fd);
            return 0;
        }
    }
    spinlock_release(&tls_lock);
    return -1;
}

int tls_get_state(int fd)
{
    for (int i = 0; i < TLS_MAX_SESSIONS; i++) {
        if (tls_sessions[i].fd == fd) {
            return tls_sessions[i].state;
        }
    }
    return TLS_STATE_NONE;
}
