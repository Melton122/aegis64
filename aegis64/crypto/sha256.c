#include <kernel/types.h>
#include <lib/string.h>

/* SHA-256 Hash — full FIPS 180-4 implementation */

struct sha256_ctx {
    uint32_t state[8];
    uint64_t count;
    uint8_t  buffer[64];
};

/* Round constants */
static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
    0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
    0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
    0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

static inline uint32_t rotr32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
static inline uint32_t ch(uint32_t x, uint32_t y, uint32_t z) { return (x & y) ^ (~x & z); }
static inline uint32_t maj(uint32_t x, uint32_t y, uint32_t z) { return (x & y) ^ (x & z) ^ (y & z); }
static inline uint32_t bsig0(uint32_t x) { return rotr32(x, 2) ^ rotr32(x, 13) ^ rotr32(x, 22); }
static inline uint32_t bsig1(uint32_t x) { return rotr32(x, 6) ^ rotr32(x, 11) ^ rotr32(x, 25); }
static inline uint32_t ssig0(uint32_t x) { return rotr32(x, 7) ^ rotr32(x, 18) ^ (x >> 3); }
static inline uint32_t ssig1(uint32_t x) { return rotr32(x, 17) ^ rotr32(x, 19) ^ (x >> 10); }

static void sha256_transform(struct sha256_ctx *ctx, const uint8_t block[64])
{
    uint32_t W[64];
    uint32_t a, b, c, d, e, f, g, h, t1, t2;

    /* Prepare message schedule */
    for (int t = 0; t < 16; t++) {
        W[t] = ((uint32_t)block[t*4] << 24) | ((uint32_t)block[t*4+1] << 16) |
                ((uint32_t)block[t*4+2] << 8) | (uint32_t)block[t*4+3];
    }
    for (int t = 16; t < 64; t++) {
        W[t] = ssig1(W[t-2]) + W[t-7] + ssig0(W[t-15]) + W[t-16];
    }

    a = ctx->state[0]; b = ctx->state[1];
    c = ctx->state[2]; d = ctx->state[3];
    e = ctx->state[4]; f = ctx->state[5];
    g = ctx->state[6]; h = ctx->state[7];

    /* 64 rounds */
    for (int t = 0; t < 64; t++) {
        t1 = h + bsig1(e) + ch(e, f, g) + K[t] + W[t];
        t2 = bsig0(a) + maj(a, b, c);
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    ctx->state[0] += a; ctx->state[1] += b;
    ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f;
    ctx->state[6] += g; ctx->state[7] += h;
}

void sha256_init(struct sha256_ctx *ctx)
{
    ctx->state[0] = 0x6a09e667;
    ctx->state[1] = 0xbb67ae85;
    ctx->state[2] = 0x3c6ef372;
    ctx->state[3] = 0xa54ff53a;
    ctx->state[4] = 0x510e527f;
    ctx->state[5] = 0x9b05688c;
    ctx->state[6] = 0x1f83d9ab;
    ctx->state[7] = 0x5be0cd19;
    ctx->count = 0;
}

void sha256_update(struct sha256_ctx *ctx, const uint8_t *data, size_t len)
{
    size_t buffer_pos = ctx->count % 64;

    ctx->count += len;

    /* Fill buffer and process full blocks */
    if (buffer_pos > 0) {
        size_t fill = 64 - buffer_pos;
        if (len < fill) {
            memcpy(ctx->buffer + buffer_pos, data, len);
            return;
        }
        memcpy(ctx->buffer + buffer_pos, data, fill);
        sha256_transform(ctx, ctx->buffer);
        data += fill;
        len -= fill;
    }

    /* Process full blocks directly from data */
    while (len >= 64) {
        sha256_transform(ctx, data);
        data += 64;
        len -= 64;
    }

    /* Copy remaining bytes to buffer */
    if (len > 0) {
        memcpy(ctx->buffer, data, len);
    }
}

void sha256_final(struct sha256_ctx *ctx, uint8_t *hash)
{
    uint64_t bits = ctx->count * 8;
    size_t pos = ctx->count % 64;

    /* Pad with 0x80 */
    ctx->buffer[pos++] = 0x80;

    /* If not enough room for length, pad and process */
    if (pos > 56) {
        memset(ctx->buffer + pos, 0, 64 - pos);
        sha256_transform(ctx, ctx->buffer);
        pos = 0;
    }

    memset(ctx->buffer + pos, 0, 56 - pos);

    /* Append length in bits as big-endian 64-bit */
    ctx->buffer[56] = (bits >> 56) & 0xFF;
    ctx->buffer[57] = (bits >> 48) & 0xFF;
    ctx->buffer[58] = (bits >> 40) & 0xFF;
    ctx->buffer[59] = (bits >> 32) & 0xFF;
    ctx->buffer[60] = (bits >> 24) & 0xFF;
    ctx->buffer[61] = (bits >> 16) & 0xFF;
    ctx->buffer[62] = (bits >>  8) & 0xFF;
    ctx->buffer[63] = (bits      ) & 0xFF;

    sha256_transform(ctx, ctx->buffer);

    /* Output hash in big-endian */
    for (int i = 0; i < 8; i++) {
        hash[i*4+0] = (ctx->state[i] >> 24) & 0xFF;
        hash[i*4+1] = (ctx->state[i] >> 16) & 0xFF;
        hash[i*4+2] = (ctx->state[i] >>  8) & 0xFF;
        hash[i*4+3] = (ctx->state[i]      ) & 0xFF;
    }
}
