#include "bt_link_proto.h"
#include <string.h>

static void write_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)(v >> 8);
}

static void write_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)(v >> 24);
}

static uint16_t read_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_le32(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

uint16_t bt_link_crc16(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFFU;
    if (!data) return crc;
    for (size_t i = 0U; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x8000U) ? (uint16_t)((crc << 1) ^ 0x1021U) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

size_t bt_link_encode_frame(uint8_t type, uint8_t seq, uint8_t flags,
                            const uint8_t *payload, size_t payload_len,
                            uint8_t *out, size_t max_out) {
    if (!out || payload_len > BT_LINK_MAX_PAYLOAD) return 0U;
    if (payload_len > 0U && !payload) return 0U;
    const size_t total = BT_LINK_HEADER_LEN + payload_len + BT_LINK_CRC_LEN;
    if (max_out < total) return 0U;

    out[0] = BT_LINK_MAGIC_0;
    out[1] = BT_LINK_MAGIC_1;
    out[2] = BT_LINK_PROTO_VER;
    out[3] = type;
    out[4] = seq;
    out[5] = flags;
    write_le16(out + 6U, (uint16_t)payload_len);
    if (payload_len > 0U) {
        memcpy(out + BT_LINK_HEADER_LEN, payload, payload_len);
    }
    const uint16_t crc = bt_link_crc16(out, BT_LINK_HEADER_LEN + payload_len);
    write_le16(out + BT_LINK_HEADER_LEN + payload_len, crc);
    return total;
}

bool bt_link_decode_frame(const uint8_t *frame, size_t len, bt_link_frame_view_t *out_view) {
    if (!frame || !out_view || len < BT_LINK_HEADER_LEN + BT_LINK_CRC_LEN) return false;
    if (frame[0] != BT_LINK_MAGIC_0 || frame[1] != BT_LINK_MAGIC_1) return false;
    if (frame[2] != BT_LINK_PROTO_VER) return false;

    const uint16_t plen = read_le16(frame + 6U);
    if (plen > BT_LINK_MAX_PAYLOAD) return false;
    const size_t expected = BT_LINK_HEADER_LEN + (size_t)plen + BT_LINK_CRC_LEN;
    if (len != expected) return false;

    const uint16_t got_crc = read_le16(frame + BT_LINK_HEADER_LEN + plen);
    const uint16_t calc_crc = bt_link_crc16(frame, BT_LINK_HEADER_LEN + plen);
    if (got_crc != calc_crc) return false;

    out_view->version = frame[2];
    out_view->type = frame[3];
    out_view->seq = frame[4];
    out_view->flags = frame[5];
    out_view->payload_len = plen;
    out_view->payload = (plen > 0U) ? (frame + BT_LINK_HEADER_LEN) : NULL;
    return true;
}

size_t bt_link_encode_hello(const bt_link_hello_t *hello, uint8_t *out, size_t max_out) {
    if (!hello || !out) return 0U;
    size_t hlen = strnlen(hello->handle, sizeof(hello->handle) - 1U);
    const size_t needed = 11U + hlen;
    if (max_out < needed || needed > BT_LINK_MAX_PAYLOAD) return 0U;

    out[0] = hello->board_type;
    out[1] = hello->char_numeric_id;
    out[2] = hello->mood_id;
    out[3] = hello->level;
    write_le16(out + 4U, hello->max_hp);
    write_le16(out + 6U, hello->atk);
    write_le16(out + 8U, hello->def);
    out[10] = (uint8_t)hlen;
    if (hlen > 0U) memcpy(out + 11U, hello->handle, hlen);
    return needed;
}

bool bt_link_decode_hello(const uint8_t *pl, size_t len, bt_link_hello_t *out) {
    if (!pl || !out || len < 11U) return false;
    const size_t hlen = pl[10];
    if (hlen >= sizeof(out->handle) || 11U + hlen != len) return false;

    memset(out, 0, sizeof(*out));
    out->board_type = pl[0];
    out->char_numeric_id = pl[1];
    out->mood_id = pl[2];
    out->level = pl[3];
    out->max_hp = read_le16(pl + 4U);
    out->atk = read_le16(pl + 6U);
    out->def = read_le16(pl + 8U);
    if (hlen > 0U) memcpy(out->handle, pl + 11U, hlen);
    out->handle[hlen] = '\0';
    return true;
}

size_t bt_link_encode_pvp_action(const bt_link_pvp_action_t *act, uint8_t *out, size_t max_out) {
    if (!act || !out || max_out < 11U) return 0U;
    write_le16(out + 0U, act->turn);
    out[2] = act->actor_slot;
    out[3] = act->action_kind;
    out[4] = act->skill_id;
    write_le16(out + 5U, (uint16_t)act->power);
    write_le32(out + 7U, act->rng_seed);
    return 11U;
}

bool bt_link_decode_pvp_action(const uint8_t *pl, size_t len, bt_link_pvp_action_t *out) {
    if (!pl || !out || len != 11U) return false;
    out->turn = read_le16(pl + 0U);
    out->actor_slot = pl[2];
    out->action_kind = pl[3];
    out->skill_id = pl[4];
    out->power = (int16_t)read_le16(pl + 5U);
    out->rng_seed = read_le32(pl + 7U);
    return true;
}

size_t bt_link_encode_pve_boss(const bt_link_pve_boss_t *boss, uint8_t *out, size_t max_out) {
    if (!boss || !out || max_out < 13U) return 0U;
    write_le16(out + 0U, boss->wave);
    write_le16(out + 2U, boss->boss_id);
    write_le16(out + 4U, boss->boss_hp);
    write_le16(out + 6U, boss->boss_max_hp);
    write_le16(out + 8U, boss->p1_hp);
    write_le16(out + 10U, boss->p2_hp);
    out[12] = boss->status_flags;
    return 13U;
}

bool bt_link_decode_pve_boss(const uint8_t *pl, size_t len, bt_link_pve_boss_t *out) {
    if (!pl || !out || len != 13U) return false;
    out->wave = read_le16(pl + 0U);
    out->boss_id = read_le16(pl + 2U);
    out->boss_hp = read_le16(pl + 4U);
    out->boss_max_hp = read_le16(pl + 6U);
    out->p1_hp = read_le16(pl + 8U);
    out->p2_hp = read_le16(pl + 10U);
    out->status_flags = pl[12];
    return true;
}
