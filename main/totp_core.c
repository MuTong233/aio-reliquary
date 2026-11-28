#include "totp_core.h"
#include <stdbool.h>
#include <string.h>

static inline uint32_t rotl32(uint32_t x, uint32_t n) {
    return (x << n) | (x >> (32U - n));
}

typedef struct {
    uint32_t state[5];
    uint64_t count;
    uint8_t buf[64];
} sha1_ctx_t;

static void sha1_transform(uint32_t state[5], const uint8_t block[64]) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) |
               ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) |
               (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 80; i++) {
        w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1U);
    }

    uint32_t a = state[0];
    uint32_t b = state[1];
    uint32_t c = state[2];
    uint32_t d = state[3];
    uint32_t e = state[4];

    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) {
            f = (b & c) | ((~b) & d);
            k = 0x5A827999U;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1U;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCU;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6U;
        }
        const uint32_t temp = rotl32(a, 5U) + f + e + k + w[i];
        e = d;
        d = c;
        c = rotl32(b, 30U);
        b = a;
        a = temp;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
}

static void sha1_init(sha1_ctx_t *ctx) {
    ctx->state[0] = 0x67452301U;
    ctx->state[1] = 0xEFCDAB89U;
    ctx->state[2] = 0x98BADCFEU;
    ctx->state[3] = 0x10325476U;
    ctx->state[4] = 0xC3D2E1F0U;
    ctx->count = 0;
}

static void sha1_update(sha1_ctx_t *ctx, const uint8_t *data, size_t len) {
    size_t idx = (size_t)(ctx->count & 63U);
    ctx->count += len;
    size_t i = 0;
    if (idx > 0 && idx + len >= 64U) {
        memcpy(ctx->buf + idx, data, 64U - idx);
        sha1_transform(ctx->state, ctx->buf);
        i = 64U - idx;
        idx = 0;
    }
    while (i + 64U <= len) {
        sha1_transform(ctx->state, data + i);
        i += 64U;
    }
    if (i < len) {
        memcpy(ctx->buf + idx, data + i, len - i);
    }
}

static void sha1_final(sha1_ctx_t *ctx, uint8_t out[20]) {
    const uint64_t total_bits = ctx->count * 8ULL;
    const uint8_t pad_80 = 0x80U;
    const uint8_t zero = 0x00U;
    sha1_update(ctx, &pad_80, 1U);
    while ((ctx->count & 63U) != 56U) {
        sha1_update(ctx, &zero, 1U);
    }
    uint8_t len_be[8];
    for (int i = 0; i < 8; i++) {
        len_be[i] = (uint8_t)(total_bits >> ((7 - i) * 8));
    }
    sha1_update(ctx, len_be, 8U);

    for (int i = 0; i < 5; i++) {
        out[i * 4] = (uint8_t)(ctx->state[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(ctx->state[i]);
    }
}

void totp_sha1(const uint8_t *data, size_t len, uint8_t out[20]) {
    sha1_ctx_t ctx;
    sha1_init(&ctx);
    if (data && len > 0) {
        sha1_update(&ctx, data, len);
    }
    sha1_final(&ctx, out);
}

void totp_hmac_sha1(const uint8_t *key, size_t key_len,
                    const uint8_t *msg, size_t msg_len, uint8_t out[20]) {
    uint8_t k_block[64];
    uint8_t k_pad[64];
    memset(k_block, 0, sizeof(k_block));

    if (key && key_len > 64U) {
        totp_sha1(key, key_len, k_block);
    } else if (key && key_len > 0) {
        memcpy(k_block, key, key_len);
    }

    for (size_t i = 0; i < 64U; i++) {
        k_pad[i] = k_block[i] ^ 0x36U;
    }
    sha1_ctx_t ctx;
    sha1_init(&ctx);
    sha1_update(&ctx, k_pad, 64U);
    if (msg && msg_len > 0) {
        sha1_update(&ctx, msg, msg_len);
    }
    uint8_t inner[20];
    sha1_final(&ctx, inner);

    for (size_t i = 0; i < 64U; i++) {
        k_pad[i] = k_block[i] ^ 0x5CU;
    }
    sha1_init(&ctx);
    sha1_update(&ctx, k_pad, 64U);
    sha1_update(&ctx, inner, 20U);
    sha1_final(&ctx, out);
}

uint32_t totp_generate(const uint8_t *key, size_t key_len,
                       uint64_t unix_sec, uint32_t step_sec, uint8_t digits) {
    if (step_sec == 0U) step_sec = 30U;
    if (digits < 1U) digits = 6U;
    if (digits > 9U) digits = 9U;

    const uint64_t counter = unix_sec / (uint64_t)step_sec;
    uint8_t msg[8];
    for (int i = 0; i < 8; i++) {
        msg[i] = (uint8_t)(counter >> ((7 - i) * 8));
    }

    uint8_t digest[20];
    totp_hmac_sha1(key, key_len, msg, sizeof(msg), digest);

    const uint8_t offset = digest[19] & 0x0FU;
    const uint32_t bin_code =
        (((uint32_t)(digest[offset] & 0x7FU)) << 24) |
        (((uint32_t)digest[offset + 1]) << 16) |
        (((uint32_t)digest[offset + 2]) << 8) |
        ((uint32_t)digest[offset + 3]);

    uint32_t mod = 1U;
    for (uint8_t i = 0; i < digits; i++) {
        mod *= 10U;
    }
    return bin_code % mod;
}

int totp_base32_decode(const char *in, uint8_t *out, size_t max_out) {
    if (!in || !out || max_out == 0U) return -1;

    uint32_t buffer = 0U;
    int bits_left = 0;
    size_t count = 0U;
    bool seen_pad = false;

    for (const char *p = in; *p != '\0'; p++) {
        const char ch = *p;
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '-') {
            continue;
        }
        if (ch == '=') {
            seen_pad = true;
            continue;
        }
        if (seen_pad) {
            return -1;
        }

        uint32_t val;
        if (ch >= 'A' && ch <= 'Z') {
            val = (uint32_t)(ch - 'A');
        } else if (ch >= 'a' && ch <= 'z') {
            val = (uint32_t)(ch - 'a');
        } else if (ch >= '2' && ch <= '7') {
            val = (uint32_t)(ch - '2') + 26U;
        } else {
            return -1;
        }

        buffer = (buffer << 5) | val;
        bits_left += 5;
        if (bits_left >= 8) {
            if (count >= max_out) return -1;
            bits_left -= 8;
            out[count++] = (uint8_t)((buffer >> bits_left) & 0xFFU);
        }
    }

    return (count > 0U) ? (int)count : -1;
}
