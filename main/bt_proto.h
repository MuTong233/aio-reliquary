#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BT_PROTO_VERSION       1U
#define BT_PROTO_NONCE_LEN     16U
#define BT_PROTO_AUTH_TAG_LEN  32U

typedef enum {
    BT_CMD_AUTH        = 0x01,
    BT_CMD_SET_WIFI    = 0x02,
    BT_CMD_GET_STATUS  = 0x03,
    BT_CMD_SYNC_TIME   = 0x04,
    BT_CMD_TOTP_UPSERT = 0x05,
    BT_CMD_TOTP_LIST   = 0x06,
    BT_CMD_TOTP_DELETE = 0x07,
    BT_CMD_PET_PING    = 0x08,
    BT_CMD_WIFI_CLEAR  = 0x09,
    BT_CMD_GET_PROFILE = 0x0A,
    BT_CMD_SET_PROFILE = 0x0B,
} bt_cmd_opcode_t;

typedef enum {
    BT_STATUS_OK              = 0x00,
    BT_STATUS_ERR_AUTH        = 0x01,
    BT_STATUS_ERR_LEN         = 0x02,
    BT_STATUS_ERR_ARG         = 0x03,
    BT_STATUS_ERR_FULL        = 0x04,
    BT_STATUS_ERR_NOT_FOUND   = 0x05,
    BT_STATUS_ERR_UNKNOWN_CMD = 0x06,
} bt_proto_status_t;

#define BT_WIFI_FLAG_CONNECT_NOW 0x01U
#define BT_WIFI_FLAG_ENABLE_WIFI 0x02U

#define BT_TIME_FLAG_SET_EPOCH   0x01U
#define BT_TIME_FLAG_SET_TZ      0x02U
#define BT_TIME_FLAG_TRIGGER_NTP 0x04U

#define BT_PET_FLAG_GREET_PAT    0x01U

#define BT_PROF_FLAG_NAME        (1U << 0)
#define BT_PROF_FLAG_TITLE       (1U << 1)
#define BT_PROF_FLAG_CONTACT     (1U << 2)
#define BT_PROF_FLAG_MOOD        (1U << 3)
#define BT_PROF_FLAG_NOTE        (1U << 4)
#define BT_PROF_FLAG_STYLE       (1U << 5)
#define BT_PROF_FLAG_SHOW_CONTACT (1U << 6)

typedef struct {
    uint8_t flags;
    uint8_t mood_id;
    uint8_t home3_style;
    uint8_t show_contact;
    char name[24];
    char title[24];
    char contact[32];
    char mood_note[32];
    char char_id[24];
} bt_profile_cmd_t;

typedef struct {
    char ssid[33];
    char pass[65];
    uint8_t flags;
} bt_wifi_cmd_t;

typedef struct {
    int64_t unix_sec;
    int8_t tz_offset_h;
    uint8_t dst_enabled;
    uint8_t flags;
} bt_sync_time_cmd_t;

typedef struct {
    char issuer[24];
    char account[32];
    uint8_t secret[40];
    uint8_t secret_len;
    uint8_t digits;
    uint16_t step_sec;
} bt_totp_cmd_t;

typedef struct {
    uint8_t wifi_state;
    int8_t rssi;
    uint8_t ipv4[4];
    uint8_t ntp_synced;
    int8_t tz_offset_h;
    uint8_t dst_enabled;
    uint8_t bat_soc;
    uint16_t bat_mv;
    uint16_t free_heap_kb;
    uint8_t totp_count;
    uint8_t pet_trust;
    uint8_t pet_mood;
    uint64_t unix_sec;
    char ssid[33];
} bt_status_info_t;

void bt_sha256(const uint8_t *data, size_t len, uint8_t out[32]);
void bt_hmac_sha256(const uint8_t *key, size_t key_len,
                    const uint8_t *msg, size_t msg_len, uint8_t out[32]);
bool bt_ct_equal(const uint8_t *a, const uint8_t *b, size_t len);

/** Format 6-byte MAC into 15-char NUL-terminated SN "AR-XXXXXXXXXXXX". */
void bt_format_sn(const uint8_t mac[6], char out[16]);

/** Compute 32-byte HMAC-SHA256(key=sn, msg="RELIQ-AUTH-V1" || nonce[16]). */
void bt_compute_auth_tag(const char *sn, const uint8_t nonce[16], uint8_t out_tag[32]);

bool bt_proto_parse_wifi(const uint8_t *payload, size_t len, bt_wifi_cmd_t *out);
bool bt_proto_parse_sync_time(const uint8_t *payload, size_t len, bt_sync_time_cmd_t *out);
bool bt_proto_parse_totp_upsert(const uint8_t *payload, size_t len, bt_totp_cmd_t *out);
bool bt_proto_parse_profile_set(const uint8_t *payload, size_t len, bt_profile_cmd_t *out);

size_t bt_proto_build_status(const bt_status_info_t *st, uint8_t *out, size_t max_out);
size_t bt_proto_build_profile_resp(const bt_profile_cmd_t *prof, uint8_t *out, size_t max_out);
size_t bt_proto_build_pet_beacon(uint8_t pet_id, uint8_t mood, uint8_t trust,
                                 const uint8_t mac[6], uint8_t out[10]);
