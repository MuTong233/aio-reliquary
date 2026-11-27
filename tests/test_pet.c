#include "pet_core.h"
#include "pet_rosmon_sprites.h"
#include "pet_sprite_dec.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void test_rosmon_sprites(void) {
    assert(g_pet_rosmon_sheet.width == PET_SPRITE_W);
    assert(g_pet_rosmon_sheet.height == PET_SPRITE_H);
    assert(g_pet_rosmon_sheet.palette != NULL);
    assert(g_pet_rosmon_sheet.anims != NULL);

    uint16_t buf_dark[PET_SPRITE_W * PET_SPRITE_H];
    uint16_t buf_light[PET_SPRITE_W * PET_SPRITE_H];
    const uint16_t bg_dark = pet_rgb888_to_565(0x13U, 0x1AU, 0x28U);
    const uint16_t bg_light = pet_rgb888_to_565(0xFFU, 0xFFU, 0xFFU);

    uint32_t total_rle = 0;
    uint32_t total_frames = 0;
    for (uint8_t a = 0; a < PET_SPRITE_ANIM_COUNT; a++) {
        const pet_sprite_anim_t *anim = &g_pet_rosmon_sheet.anims[a];
        assert(anim->frame_count > 0U);
        assert(anim->frame_ms > 0U);
        for (uint8_t f = 0; f < anim->frame_count; f++) {
            total_rle += anim->frames[f].rle_size;
            total_frames++;

            assert(pet_sprite_decode_rgb565(&g_pet_rosmon_sheet, a, f, bg_dark, false, 77U, buf_dark));
            assert(pet_sprite_decode_rgb565(&g_pet_rosmon_sheet, a, f, bg_light, true, 84U, buf_light));

            uint32_t diff_dark = 0;
            uint32_t diff_light = 0;
            for (size_t i = 0; i < PET_SPRITE_W * PET_SPRITE_H; i++) {
                if (buf_dark[i] != bg_dark) diff_dark++;
                if (buf_light[i] != bg_light) diff_light++;
            }
            assert(diff_dark > 400U);
            assert(diff_light > 400U);
        }
    }
    assert(total_rle < 350000U);
    printf("  rosmon_sprites: PASS (%u frames, %u RLE bytes)\n",
           (unsigned)total_frames, (unsigned)total_rle);
}

static void test_pet_core_sim(void) {
    pet_state_t st;
    int64_t t0 = 1795740000LL;
    pet_core_init(&st, t0);
    assert(st.hunger == 80U && st.thirst == 80U && st.mood == 85U && st.energy == 85U);
    assert(st.trust == 20U);
    assert(st.voice_id == PET_VOICE_GREET);

    /* Trust < 40 -> shy tap reaction */
    assert(pet_core_perform_action(&st, PET_ACT_PAT, t0 + 1) == PET_VOICE_TAP_SHY);
    assert(st.cur_anim == PET_ANIM_INTERACT);
    assert(st.mood == 97U && st.trust == 22U);

    /* Raise trust >= 40 -> trust tap / meow */
    for (int i = 0; i < 10; i++) {
        pet_voice_id_t v = pet_core_perform_action(&st, PET_ACT_PAT, t0 + 2 + i);
        if (st.trust >= 40U) {
            assert(v == PET_VOICE_TAP_TRUST || v == PET_VOICE_MEOW);
        }
    }
    assert(st.trust >= 40U);

    /* Feed & Drink */
    st.hunger = 50U;
    st.thirst = 50U;
    assert(pet_core_perform_action(&st, PET_ACT_FEED, t0 + 20) == PET_VOICE_FEED);
    assert(st.hunger == 78U && st.thirst == 46U);
    assert(pet_core_perform_action(&st, PET_ACT_DRINK, t0 + 21) == PET_VOICE_DRINK);
    assert(st.thirst == 78U);

    /* Play & low-energy guard */
    assert(pet_core_perform_action(&st, PET_ACT_PLAY, t0 + 22) == PET_VOICE_NOTES ||
           st.voice_id == PET_VOICE_MEOW);
    assert(st.cur_anim == PET_ANIM_MOVE);
    assert(st.energy == 75U);

    st.energy = 10U;
    assert(pet_core_perform_action(&st, PET_ACT_PLAY, t0 + 23) == PET_VOICE_TIRED);
    assert(st.cur_anim == PET_ANIM_SIT);

    /* Sleep toggle & recovery */
    assert(pet_core_perform_action(&st, PET_ACT_SLEEP, t0 + 24) == PET_VOICE_SLEEPING);
    assert(st.sleeping == 1U && st.cur_anim == PET_ANIM_SLEEP);

    /* 30 minutes sleeping -> +60 energy -> 70 */
    pet_core_apply_elapsed(&st, t0 + 24 + 30 * 60);
    assert(st.energy == 70U && st.sleeping == 1U);

    /* Wake up */
    assert(pet_core_perform_action(&st, PET_ACT_SLEEP, t0 + 2000) == PET_VOICE_GREET);
    assert(st.sleeping == 0U && st.cur_anim == PET_ANIM_RELAX);

    /* Walking bounds & mirror_x during Move */
    st.cur_anim = PET_ANIM_MOVE;
    st.anim_hold_ms = 5000U;
    st.move_dir = 1;
    bool saw_pos_flip = false;
    for (int i = 0; i < 80; i++) {
        pet_core_tick_ms(&st, 80U, t0 + 2001);
        assert(st.pos_x >= -34 && st.pos_x <= 34);
        assert(st.mirror_x == (st.move_dir < 0));
        if (st.move_dir == -1) saw_pos_flip = true;
    }
    assert(saw_pos_flip);

    /* 48h offline decay must floor cleanly at 15 */
    pet_core_apply_elapsed(&st, t0 + 2001 + 48 * 3600);
    assert(st.hunger >= 15U && st.thirst >= 15U && st.mood >= 15U && st.energy >= 15U);

    /* Talk cycles voice lines */
    assert(pet_core_talk(&st) != PET_VOICE_NONE);

    printf("  pet_core_sim: PASS (actions, trust voices, walking, sleep, 48h decay floor)\n");
}

int main(void) {
    printf("test_pet:\n");
    test_rosmon_sprites();
    test_pet_core_sim();
    printf("test_pet: PASS\n");
    return 0;
}
