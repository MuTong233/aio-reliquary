#include "bt_proto.h"
#include <stdio.h>
#include <string.h>

static inline uint32_t rotr32(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32U - n));
}

typedef struct {
    uint32_t state[8];
    uint64_t count;
    uint8_t buf[64];
} sha256_ctx_t;

static const uint32_t K256[64] = {
    0x428A2F98U, 0x71374491U, 0xB5C0FBCFU, 0xE9B5DBA5U,
    0x3956C25BU, 0x59F111F1U, 0x923F82A4U, 0xAB1C5ED5U,
    0xD807AA98U, 0x12835B01U, 0x243185BEU, 0x550C7DC3U,
    0x72BE5D74U, 0x80DEB1FEU, 0x9BDC06A7U, 0xC19BF174U,
    0xE49B69C1U, 0xEFBE4786U, 0x0FC19DC6U, 0x240CA1CCU,
    0x2DE92C6FU, 0x4A7484AAU, 0x5CB0A9DCU, 0x76F988DAU,
    0x983E5152U, 0xA831C66DU, 0xB00327C8U, 0xBF597FC7U,
    0xC6E00BF3U, 0xD5A79147U, 0x06CA6351U, 0x14292967U,
    0x27B70A85U, 0x2E1B2138U, 0x4D2C6DFCU, 0x53380D13U,
    0x650A7354U, 0x766A0ABBU, 0x81C2C92EU, 0x92722C85U,
    0xA2BFE8A1U, 0xA81A664BU, 0xC24B8B70U, 0xC76C51A3U,
    0xD192E819U, 0xD6990624U, 0xF40E3585U, 0x106AA070U,
    0x19A4C116U, 0x1E376C08U, 0x2748774CU, 0x34B0BCB5U,
    0x391C0CB3U, 0x4ED8AA4AU, 0x5B9CCA4FU, 0x682E6FF3U,
    0x748F82EEU, 0x78A5636FU, 0x84C87814U, 0x8CC70208U,
    0x90BEFFFAU, 0xA4506CEBU, 0xBEF9A3F7U, 0xC67178F2U,
};

static void sha256_transform(uint32_t state[8], const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) |
               ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) |
               (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        const uint32_t s0 = rotr32(w[i - 15], 7U) ^ rotr32(w[i - 15], 18U) ^ (w[i - 15] >> 3);
        const uint32_t s1 = rotr32(w[i - 2], 17U) ^ rotr32(w[i - 2], 19U) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];

    for (int i = 0; i < 64; i++) {
        const uint32_t S1 = rotr32(e, 6U) ^ rotr32(e, 11U) ^ rotr32(e, 25U);
        const uint32_t ch = (e & f) ^ ((~e) & g);
        const uint32_t temp1 = h + S1 + ch + K256[i] + w[i];
        const uint32_t S0 = rotr32(a, 2U) ^ rotr32(a, 13U) ^ rotr32(a, 22U);
        const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t temp2 = S0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

static void sha256_init(sha256_ctx_t *ctx) {
    ctx->state[0] = 0x6A09E667U;
    ctx->state[1] = 0xBB67AE85U;
    ctx->state[2] = 0x3C6EF372U;
    ctx->state[3] = 0xA54FF53AU;
    ctx->state[4] = 0x510E527FU;
    ctx->state[5] = 0x9B05688CU;
    ctx->state[6] = 0x1F83D9ABU;
    ctx->state[7] = 0x5BE0CD19U;
    ctx->count = 0U;
}

static void sha256_update(sha256_ctx_t *ctx, const uint8_t *data, size_t len) {
    size_t idx = (size_t)(ctx->count & 63U);
    ctx->count += len;
    size_t i = 0U;
    if (idx > 0U && idx + len >= 64U) {
        memcpy(ctx->buf + idx, data, 64U - idx);
        sha256_transform(ctx->state, ctx->buf);
        i = 64U - idx;
        idx = 0U;
    }
    while (i + 64U <= len) {
        sha256_transform(ctx->state, data + i);
        i += 64U;
    }
    if (i < len) {
        memcpy(ctx->buf + idx, data + i, len - i);
    }
}

static void sha256_final(sha256_ctx_t *ctx, uint8_t out[32]) {
    const uint64_t total_bits = ctx->count * 8ULL;
    const uint8_t pad_80 = 0x80U;
    const uint8_t zero = 0x00U;
    sha256_update(ctx, &pad_80, 1U);
    while ((ctx->count & 63U) != 56U) {
        sha256_update(ctx, &zero, 1U);
    }
    uint8_t len_be[8];
    for (int i = 0; i < 8; i++) {
        len_be[i] = (uint8_t)(total_bits >> ((7 - i) * 8));
    }
    sha256_update(ctx, len_be, 8U);

    for (int i = 0; i < 8; i++) {
        out[i * 4 + 0] = (uint8_t)(ctx->state[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(ctx->state[i]);
    }
}

void bt_sha256(const uint8_t *data, size_t len, uint8_t out[32]) {
    sha256_ctx_t ctx;
    sha256_init(&ctx);
    if (data && len > 0U) {
        sha256_update(&ctx, data, len);
    }
    sha256_final(&ctx, out);
}

void bt_hmac_sha256(const uint8_t *key, size_t key_len,
                    const uint8_t *msg, size_t msg_len, uint8_t out[32]) {
    uint8_t k_block[64];
    uint8_t k_pad[64];
    memset(k_block, 0, sizeof(k_block));

    if (key && key_len > 64U) {
        bt_sha256(key, key_len, k_block);
    } else if (key && key_len > 0U) {
        memcpy(k_block, key, key_len);
    }

    for (size_t i = 0; i < 64U; i++) {
        k_pad[i] = k_block[i] ^ 0x36U;
    }
    sha256_ctx_t ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, k_pad, 64U);
    if (msg && msg_len > 0U) {
        sha256_update(&ctx, msg, msg_len);
    }
    uint8_t inner[32];
    sha256_final(&ctx, inner);

    for (size_t i = 0; i < 64U; i++) {
        k_pad[i] = k_block[i] ^ 0x5CU;
    }
    sha256_init(&ctx);
    sha256_update(&ctx, k_pad, 64U);
    sha256_update(&ctx, inner, 32U);
    sha256_final(&ctx, out);
}

bool bt_ct_equal(const uint8_t *a, const uint8_t *b, size_t len) {
    if (!a || !b) return false;
    uint8_t diff = 0U;
    for (size_t i = 0; i < len; i++) {
        diff |= (uint8_t)(a[i] ^ b[i]);
    }
    return diff == 0U;
}

void bt_format_sn(const uint8_t mac[6], char out[16]) {
    if (!mac || !out) return;
    snprintf(out, 16, "AR-%02X%02X%02X%02X%02X%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

void bt_compute_auth_tag(const char *sn, const uint8_t nonce[16], uint8_t out_tag[32]) {
    static const char PREFIX[] = "RELIQ-AUTH-V1";
    uint8_t msg[29];
    memcpy(msg, PREFIX, 13U);
    memcpy(msg + 13U, nonce, 16U);
    const size_t sn_len = sn ? strlen(sn) : 0U;
    bt_hmac_sha256((const uint8_t *)sn, sn_len, msg, sizeof(msg), out_tag);
}

bool bt_proto_parse_wifi(const uint8_t *payload, size_t len, bt_wifi_cmd_t *out) {
    if (!payload || !out || len < 3U) return false;
    memset(out, 0, sizeof(*out));

    size_t pos = 0U;
    const size_t ssid_len = payload[pos++];
    if (ssid_len == 0U || ssid_len > 32U || pos + ssid_len >= len) return false;
    memcpy(out->ssid, payload + pos, ssid_len);
    out->ssid[ssid_len] = '\0';
    pos += ssid_len;

    const size_t pass_len = payload[pos++];
    if (pass_len > 64U || pos + pass_len >= len) return false;
    if (pass_len > 0U) {
        memcpy(out->pass, payload + pos, pass_len);
    }
    out->pass[pass_len] = '\0';
    pos += pass_len;

    if (pos + 1U != len) return false;
    out->flags = payload[pos];
    return true;
}

bool bt_proto_parse_sync_time(const uint8_t *payload, size_t len, bt_sync_time_cmd_t *out) {
    if (!payload || !out || len != 11U) return false;
    uint64_t u = 0ULL;
    for (int i = 0; i < 8; i++) {
        u |= ((uint64_t)payload[i]) << (i * 8);
    }
    out->unix_sec = (int64_t)u;
    out->tz_offset_h = (int8_t)payload[8];
    out->dst_enabled = payload[9] ? 1U : 0U;
    out->flags = payload[10];
    return true;
}

bool bt_proto_parse_totp_upsert(const uint8_t *payload, size_t len, bt_totp_cmd_t *out) {
    if (!payload || !out || len < 7U) return false;
    memset(out, 0, sizeof(*out));

    size_t pos = 0U;
    const size_t issuer_len = payload[pos++];
    if (issuer_len >= sizeof(out->issuer) || pos + issuer_len >= len) return false;
    if (issuer_len > 0U) memcpy(out->issuer, payload + pos, issuer_len);
    out->issuer[issuer_len] = '\0';
    pos += issuer_len;

    const size_t acct_len = payload[pos++];
    if (acct_len >= sizeof(out->account) || pos + acct_len >= len) return false;
    if (acct_len > 0U) memcpy(out->account, payload + pos, acct_len);
    out->account[acct_len] = '\0';
    pos += acct_len;

    const size_t sec_len = payload[pos++];
    if (sec_len == 0U || sec_len > sizeof(out->secret) || pos + sec_len + 3U != len) return false;
    memcpy(out->secret, payload + pos, sec_len);
    out->secret_len = (uint8_t)sec_len;
    pos += sec_len;

    out->digits = payload[pos++];
    if (out->digits < 4U || out->digits > 8U) out->digits = 6U;
    out->step_sec = (uint16_t)payload[pos] | ((uint16_t)payload[pos + 1U] << 8);
    if (out->step_sec == 0U) out->step_sec = 30U;
    return true;
}

size_t bt_proto_build_status(const bt_status_info_t *st, uint8_t *out, size_t max_out) {
    if (!st || !out) return 0U;
    const size_t ssid_len = strlen(st->ssid);
    const size_t capped_ssid = (ssid_len > 32U) ? 32U : ssid_len;
    const size_t needed = 27U + capped_ssid;
    if (max_out < needed) return 0U;

    size_t p = 0U;
    out[p++] = BT_PROTO_VERSION;
    out[p++] = st->wifi_state;
    out[p++] = (uint8_t)st->rssi;
    out[p++] = st->ipv4[0];
    out[p++] = st->ipv4[1];
    out[p++] = st->ipv4[2];
    out[p++] = st->ipv4[3];
    out[p++] = st->ntp_synced ? 1U : 0U;
    out[p++] = (uint8_t)st->tz_offset_h;
    out[p++] = st->dst_enabled ? 1U : 0U;
    out[p++] = st->bat_soc;
    out[p++] = (uint8_t)(st->bat_mv & 0xFFU);
    out[p++] = (uint8_t)(st->bat_mv >> 8);
    out[p++] = (uint8_t)(st->free_heap_kb & 0xFFU);
    out[p++] = (uint8_t)(st->free_heap_kb >> 8);
    out[p++] = st->totp_count;
    out[p++] = st->pet_trust;
    out[p++] = st->pet_mood;
    for (int i = 0; i < 8; i++) {
        out[p++] = (uint8_t)((st->unix_sec >> (i * 8)) & 0xFFULL);
    }
    out[p++] = (uint8_t)capped_ssid;
    if (capped_ssid > 0U) {
        memcpy(out + p, st->ssid, capped_ssid);
        p += capped_ssid;
    }
    return p;
}

static bool read_len_str(const uint8_t *buf, size_t len, size_t *pos,
                         char *dst, size_t dst_cap) {
    if (*pos >= len) return false;
    const size_t slen = buf[(*pos)++];
    if (slen >= dst_cap || *pos + slen > len) return false;
    if (slen > 0U) {
        memcpy(dst, buf + *pos, slen);
    }
    dst[slen] = '\0';
    *pos += slen;
    return true;
}

static bool write_len_str(uint8_t *out, size_t max_out, size_t *pos,
                          const char *src, size_t max_str_bytes) {
    const size_t raw = src ? strlen(src) : 0U;
    const size_t slen = (raw > max_str_bytes) ? max_str_bytes : raw;
    if (*pos + 1U + slen > max_out) return false;
    out[(*pos)++] = (uint8_t)slen;
    if (slen > 0U) {
        memcpy(out + *pos, src, slen);
        *pos += slen;
    }
    return true;
}

bool bt_proto_parse_profile_set(const uint8_t *payload, size_t len, bt_profile_cmd_t *out) {
    if (!payload || !out || len < 8U) return false;
    memset(out, 0, sizeof(*out));

    size_t pos = 0U;
    out->flags = payload[pos++];
    out->mood_id = payload[pos++];
    out->home3_style = payload[pos++];
    out->show_contact = payload[pos++];

    if (!read_len_str(payload, len, &pos, out->name, sizeof(out->name))) return false;
    if (!read_len_str(payload, len, &pos, out->title, sizeof(out->title))) return false;
    if (!read_len_str(payload, len, &pos, out->contact, sizeof(out->contact))) return false;
    if (!read_len_str(payload, len, &pos, out->mood_note, sizeof(out->mood_note))) return false;
    return pos == len;
}

size_t bt_proto_build_profile_resp(const bt_profile_cmd_t *prof, uint8_t *out, size_t max_out) {
    if (!prof || !out || max_out < 9U) return 0U;

    size_t p = 0U;
    out[p++] = BT_PROTO_VERSION;
    out[p++] = prof->mood_id;
    out[p++] = prof->home3_style;
    out[p++] = prof->show_contact ? 1U : 0U;

    if (!write_len_str(out, max_out, &p, prof->name, sizeof(prof->name) - 1U)) return 0U;
    if (!write_len_str(out, max_out, &p, prof->title, sizeof(prof->title) - 1U)) return 0U;
    if (!write_len_str(out, max_out, &p, prof->contact, sizeof(prof->contact) - 1U)) return 0U;
    if (!write_len_str(out, max_out, &p, prof->mood_note, sizeof(prof->mood_note) - 1U)) return 0U;
    if (!write_len_str(out, max_out, &p, prof->char_id, sizeof(prof->char_id) - 1U)) return 0U;
    return p;
}

size_t bt_proto_build_pet_beacon(uint8_t pet_id, uint8_t mood, uint8_t trust,
                                 const uint8_t mac[6], uint8_t out[10]) {
    if (!out || !mac) return 0U;
    out[0] = 0xFFU;
    out[1] = 0xFFU;
    out[2] = 'R';
    out[3] = 'Q';
    out[4] = BT_PROTO_VERSION;
    out[5] = pet_id;
    out[6] = mood;
    out[7] = trust;
    out[8] = mac[4];
    out[9] = mac[5];
    return 10U;
}
