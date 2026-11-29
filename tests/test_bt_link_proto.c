#include "bt_link_proto.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    printf("test_bt_link_proto:\n");

    /* Known CRC-16/CCITT-FALSE check vector ("123456789" -> 0x29B1) */
    const uint8_t vec[] = "123456789";
    assert(bt_link_crc16(vec, 9U) == 0x29B1U);

    bt_link_hello_t h_in = {
        .board_type = BT_LINK_BOARD_ESP32C3,
        .char_numeric_id = 1U,
        .mood_id = 3U,
        .level = 90U,
        .max_hp = 1944U,
        .atk = 688U,
        .def = 245U,
        .handle = "Doctor",
    };
    uint8_t pl[BT_LINK_MAX_PAYLOAD];
    size_t plen = bt_link_encode_hello(&h_in, pl, sizeof(pl));
    assert(plen == 17U);

    uint8_t frame[BT_LINK_MAX_FRAME];
    size_t flen = bt_link_encode_frame(BT_LINK_MSG_HELLO, 7U, 0x01U, pl, plen, frame, sizeof(frame));
    assert(flen == BT_LINK_HEADER_LEN + plen + BT_LINK_CRC_LEN);

    bt_link_frame_view_t view = {0};
    assert(bt_link_decode_frame(frame, flen, &view));
    assert(view.type == BT_LINK_MSG_HELLO && view.seq == 7U && view.flags == 0x01U);

    bt_link_hello_t h_out = {0};
    assert(bt_link_decode_hello(view.payload, view.payload_len, &h_out));
    assert(h_out.board_type == BT_LINK_BOARD_ESP32C3);
    assert(h_out.max_hp == 1944U && h_out.atk == 688U && h_out.def == 245U);
    assert(strcmp(h_out.handle, "Doctor") == 0);

    /* Corrupt CRC -> rejected */
    frame[flen - 1U] ^= 0x01U;
    assert(!bt_link_decode_frame(frame, flen, &view));

    /* PvP action roundtrip */
    bt_link_pvp_action_t act_in = {
        .turn = 4U,
        .actor_slot = 0U,
        .action_kind = BT_LINK_ACT_SKILL,
        .skill_id = 3U,
        .power = 1204,
        .rng_seed = 0xDEADBEEFU,
    };
    plen = bt_link_encode_pvp_action(&act_in, pl, sizeof(pl));
    assert(plen == 11U);
    bt_link_pvp_action_t act_out = {0};
    assert(bt_link_decode_pvp_action(pl, plen, &act_out));
    assert(act_out.turn == 4U && act_out.action_kind == BT_LINK_ACT_SKILL);
    assert(act_out.power == 1204 && act_out.rng_seed == 0xDEADBEEFU);

    /* PvE boss sync roundtrip */
    bt_link_pve_boss_t boss_in = {
        .wave = 2U,
        .boss_id = 109U,
        .boss_hp = 8500U,
        .boss_max_hp = 12000U,
        .p1_hp = 1620U,
        .p2_hp = 1800U,
        .status_flags = 0x03U,
    };
    plen = bt_link_encode_pve_boss(&boss_in, pl, sizeof(pl));
    assert(plen == 13U);
    bt_link_pve_boss_t boss_out = {0};
    assert(bt_link_decode_pve_boss(pl, plen, &boss_out));
    assert(boss_out.wave == 2U && boss_out.boss_hp == 8500U && boss_out.p2_hp == 1800U);

    printf("test_bt_link_proto: PASS\n");
    return 0;
}
