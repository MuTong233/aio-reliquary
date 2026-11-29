#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Portable BLE / UART peer-to-peer game & profile link framing (pure C99). */

#define BT_LINK_MAGIC_0        0x52U /* 'R' */
#define BT_LINK_MAGIC_1        0x4CU /* 'L' */
#define BT_LINK_PROTO_VER      2U
#define BT_LINK_HEADER_LEN     8U
#define BT_LINK_CRC_LEN        2U
#define BT_LINK_MAX_PAYLOAD    128U
#define BT_LINK_MAX_FRAME      (BT_LINK_HEADER_LEN + BT_LINK_MAX_PAYLOAD + BT_LINK_CRC_LEN)

typedef enum {
    BT_LINK_BOARD_ESP32C3 = 0x01, /* FoloToy AI Passport / aio-reliquary */
    BT_LINK_BOARD_RP2350  = 0x02, /* Waveshare RP2350 / arp-requiem */
    BT_LINK_BOARD_HOST    = 0x7F, /* PC / Browser bridge */
} bt_link_board_t;

typedef enum {
    BT_LINK_MSG_BEACON       = 0x01,
    BT_LINK_MSG_HELLO        = 0x02,
    BT_LINK_MSG_PROFILE_XCHG = 0x03,
    BT_LINK_MSG_LOBBY_INVITE = 0x04,
    BT_LINK_MSG_LOBBY_ACCEPT = 0x05,
    BT_LINK_MSG_PVP_ACTION   = 0x06,
    BT_LINK_MSG_PVP_STATE    = 0x07,
    BT_LINK_MSG_PVE_BOSS_SYNC= 0x08,
    BT_LINK_MSG_ACK          = 0x09,
} bt_link_msg_type_t;

typedef enum {
    BT_LINK_ACT_ATTACK = 0,
    BT_LINK_ACT_SKILL  = 1,
    BT_LINK_ACT_GUARD  = 2,
    BT_LINK_ACT_ITEM   = 3,
} bt_link_action_kind_t;

typedef struct {
    uint8_t version;
    uint8_t type;
    uint8_t seq;
    uint8_t flags;
    uint16_t payload_len;
    const uint8_t *payload;
} bt_link_frame_view_t;

typedef struct {
    uint8_t board_type;
    uint8_t char_numeric_id;
    uint8_t mood_id;
    uint8_t level;
    uint16_t max_hp;
    uint16_t atk;
    uint16_t def;
    char handle[24];
} bt_link_hello_t;

typedef struct {
    uint16_t turn;
    uint8_t actor_slot;
    uint8_t action_kind;
    uint8_t skill_id;
    int16_t power;
    uint32_t rng_seed;
} bt_link_pvp_action_t;

typedef struct {
    uint16_t wave;
    uint16_t boss_id;
    uint16_t boss_hp;
    uint16_t boss_max_hp;
    uint16_t p1_hp;
    uint16_t p2_hp;
    uint8_t status_flags;
} bt_link_pve_boss_t;

/** Compute standard CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF). */
uint16_t bt_link_crc16(const uint8_t *data, size_t len);

/** Wrap a payload in a framed packet with magic, header, and trailing CRC-16. */
size_t bt_link_encode_frame(uint8_t type, uint8_t seq, uint8_t flags,
                            const uint8_t *payload, size_t payload_len,
                            uint8_t *out, size_t max_out);

/** Validate magic, version, length, and CRC-16, returning a zero-copy payload view. */
bool bt_link_decode_frame(const uint8_t *frame, size_t len, bt_link_frame_view_t *out_view);

size_t bt_link_encode_hello(const bt_link_hello_t *hello, uint8_t *out, size_t max_out);
bool bt_link_decode_hello(const uint8_t *pl, size_t len, bt_link_hello_t *out);

size_t bt_link_encode_pvp_action(const bt_link_pvp_action_t *act, uint8_t *out, size_t max_out);
bool bt_link_decode_pvp_action(const uint8_t *pl, size_t len, bt_link_pvp_action_t *out);

size_t bt_link_encode_pve_boss(const bt_link_pve_boss_t *boss, uint8_t *out, size_t max_out);
bool bt_link_decode_pve_boss(const uint8_t *pl, size_t len, bt_link_pve_boss_t *out);
