#include "bt_proto.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void hex_to_bytes(const char *hex, uint8_t *out, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned int v = 0;
        assert(sscanf(hex + i * 2U, "%2x", &v) == 1);
        out[i] = (uint8_t)v;
    }
}

static void test_sha256_and_hmac(void) {
    uint8_t digest[32];
    uint8_t expect[32];

    /* NIST FIPS 180-4 SHA-256("abc") */
    bt_sha256((const uint8_t *)"abc", 3U, digest);
    hex_to_bytes("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", expect, 32U);
    assert(memcmp(digest, expect, 32U) == 0);

    /* RFC 4231 Test Case 2: key="Jefe", data="what do ya want for nothing?" */
    const char *msg = "what do ya want for nothing?";
    bt_hmac_sha256((const uint8_t *)"Jefe", 4U, (const uint8_t *)msg, strlen(msg), digest);
    hex_to_bytes("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843", expect, 32U);
    assert(memcmp(digest, expect, 32U) == 0);

    printf("  sha256_and_hmac: PASS (FIPS 180-4 + RFC 4231 vectors)\n");
}

static void test_sn_and_auth_tag(void) {
    const uint8_t mac[6] = { 0x4C, 0x11, 0xAE, 0x32, 0x51, 0x04 };
    char sn[16];
    bt_format_sn(mac, sn);
    assert(strcmp(sn, "AR-4C11AE325104") == 0);

    uint8_t nonce[16];
    for (int i = 0; i < 16; i++) nonce[i] = (uint8_t)(i * 17 + 3);
    uint8_t tag1[32], tag2[32];
    bt_compute_auth_tag(sn, nonce, tag1);
    bt_compute_auth_tag("AR-4C11AE325104", nonce, tag2);
    assert(bt_ct_equal(tag1, tag2, 32U));

    tag2[15] ^= 0x01U;
    assert(!bt_ct_equal(tag1, tag2, 32U));
    printf("  sn_and_auth_tag: PASS\n");
}

static void test_wifi_and_time_parsers(void) {
    /* Wi-Fi payload: "MyWiFi" (6) + "pass1234" (8) + flags=0x03 */
    const uint8_t wifi_pl[] = {
        6, 'M', 'y', 'W', 'i', 'F', 'i',
        8, 'p', 'a', 's', 's', '1', '2', '3', '4',
        0x03,
    };
    bt_wifi_cmd_t wcmd;
    assert(bt_proto_parse_wifi(wifi_pl, sizeof(wifi_pl), &wcmd));
    assert(strcmp(wcmd.ssid, "MyWiFi") == 0);
    assert(strcmp(wcmd.pass, "pass1234") == 0);
    assert(wcmd.flags == 0x03U);

    /* Reject empty SSID or truncated length */
    const uint8_t bad_wifi[] = { 0, 0, 0x01 };
    assert(!bt_proto_parse_wifi(bad_wifi, sizeof(bad_wifi), &wcmd));
    assert(!bt_proto_parse_wifi(wifi_pl, sizeof(wifi_pl) - 1U, &wcmd));

    /* Sync time payload: 1795800000 (0x6B0AC0C0 LE), tz=-5 (0xFB), dst=1, flags=7 */
    const int64_t epoch = 1795800000LL;
    uint8_t time_pl[11];
    for (int i = 0; i < 8; i++) time_pl[i] = (uint8_t)(((uint64_t)epoch >> (i * 8)) & 0xFFULL);
    time_pl[8] = (uint8_t)(int8_t)(-5);
    time_pl[9] = 1U;
    time_pl[10] = 0x07U;
    bt_sync_time_cmd_t tcmd;
    assert(bt_proto_parse_sync_time(time_pl, sizeof(time_pl), &tcmd));
    assert(tcmd.unix_sec == epoch);
    assert(tcmd.tz_offset_h == -5);
    assert(tcmd.dst_enabled == 1U);
    assert(tcmd.flags == 0x07U);
    assert(!bt_proto_parse_sync_time(time_pl, 10U, &tcmd));
    printf("  wifi_and_time_parsers: PASS\n");
}

static void test_totp_and_status_builders(void) {
    /* TOTP upsert: issuer="GitHub" (6), acct="u@x" (3), secret="12345" (5), digits=6, step=30 */
    const uint8_t tpl[] = {
        6, 'G', 'i', 't', 'H', 'u', 'b',
        3, 'u', '@', 'x',
        5, '1', '2', '3', '4', '5',
        6, 30, 0,
    };
    bt_totp_cmd_t acmd;
    assert(bt_proto_parse_totp_upsert(tpl, sizeof(tpl), &acmd));
    assert(strcmp(acmd.issuer, "GitHub") == 0);
    assert(strcmp(acmd.account, "u@x") == 0);
    assert(acmd.secret_len == 5U);
    assert(acmd.digits == 6U);
    assert(acmd.step_sec == 30U);

    bt_status_info_t st = {
        .wifi_state = 3,
        .rssi = -52,
        .ipv4 = { 192, 168, 1, 88 },
        .ntp_synced = 1,
        .tz_offset_h = 8,
        .dst_enabled = 0,
        .bat_soc = 94,
        .bat_mv = 4120,
        .free_heap_kb = 128,
        .totp_count = 4,
        .pet_trust = 41,
        .pet_mood = 100,
        .unix_sec = 1795800000ULL,
        .ssid = "LabNet",
    };
    uint8_t sbuf[64];
    const size_t slen = bt_proto_build_status(&st, sbuf, sizeof(sbuf));
    assert(slen == 27U + 6U);
    assert(sbuf[0] == BT_PROTO_VERSION);
    assert((int8_t)sbuf[2] == -52);
    assert(sbuf[8] == 8U);

    const uint8_t mac[6] = { 0x4C, 0x11, 0xAE, 0x32, 0x51, 0x04 };
    uint8_t beacon[10];
    assert(bt_proto_build_pet_beacon(1, 99, 41, mac, beacon) == 10U);
    assert(beacon[2] == 'R' && beacon[3] == 'Q' && beacon[8] == 0x51 && beacon[9] == 0x04);

    /* Profile set parse + response build */
    const uint8_t prof_req[] = {
        (uint8_t)(BT_PROF_FLAG_NAME | BT_PROF_FLAG_MOOD | BT_PROF_FLAG_STYLE),
        2U, 1U, 0U,
        6, 'D', 'o', 'c', 't', 'o', 'r',
        0,
        0,
        0,
    };
    bt_profile_cmd_t pcmd;
    assert(bt_proto_parse_profile_set(prof_req, sizeof(prof_req), &pcmd));
    assert(pcmd.mood_id == 2U && pcmd.home3_style == 1U && strcmp(pcmd.name, "Doctor") == 0);
    snprintf(pcmd.char_id, sizeof(pcmd.char_id), "%s", "char_391_rosmon");
    uint8_t pbuf[160];
    const size_t plen = bt_proto_build_profile_resp(&pcmd, pbuf, sizeof(pbuf));
    assert(plen > 20U && pbuf[0] == BT_PROTO_VERSION && pbuf[1] == 2U);
    printf("  totp_and_status_builders: PASS\n");
}

int main(void) {
    printf("test_bt_proto:\n");
    test_sha256_and_hmac();
    test_sn_and_auth_tag();
    test_wifi_and_time_parsers();
    test_totp_and_status_builders();
    printf("test_bt_proto: PASS\n");
    return 0;
}
