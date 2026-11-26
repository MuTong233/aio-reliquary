#include "ui_app.h"
#include "ui_theme.h"
#include "esp_random.h"
#include "i18n.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

static const uint8_t DIE_FACES[] = { 4, 6, 8, 10, 12, 20, 100 };
#define DIE_TYPE_COUNT ((int)(sizeof(DIE_FACES) / sizeof(DIE_FACES[0])))
#define MAX_DICE       4

static int s_face_idx = 1; /* d6 */
static int s_qty = 1;
static uint16_t s_vals[MAX_DICE] = { 6, 1, 1, 1 };
static uint16_t s_total = 6;
static uint16_t s_hist[3] = { 0, 0, 0 };
static int s_hist_cnt = 0;

static int s_anim_steps = 0;
static lv_timer_t *s_roll_timer;

static lv_obj_t *s_spec_lbl;
static lv_obj_t *s_die_box;
static lv_obj_t *s_pips[9];
static lv_obj_t *s_big_lbl;
static lv_obj_t *s_detail_lbl;
static lv_obj_t *s_hist_lbl;

static uint16_t roll_one(uint8_t sides) {
    return (uint16_t)((esp_random() % sides) + 1U);
}

static void update_pips(uint8_t face) {
    static const uint16_t masks[7] = {
        0x000,
        0x010, /* 1: center */
        0x101, /* 2: TL + BR */
        0x111, /* 3: TL + C + BR */
        0x145, /* 4: TL + TR + BL + BR (bits 0,2,6,8 = 0x145) */
        0x155, /* 5: corners + C */
        0x16D, /* 6: left col (0,3,6) + right col (2,5,8) -> 0x16D */
    };
    const uint16_t mask = (face >= 1U && face <= 6U) ? masks[face] : 0U;
    for (int i = 0; i < 9; i++) {
        if (!s_pips[i]) continue;
        lv_obj_set_hidden(s_pips[i], ((mask >> i) & 1U) == 0U);
    }
}

static void refresh_ui(void) {
    const uint8_t sides = DIE_FACES[s_face_idx];
    const bool single_d6 = (s_qty == 1 && sides == 6U);

    if (s_spec_lbl) {
        lv_label_set_text_fmt(s_spec_lbl, "%d × d%u", s_qty, (unsigned)sides);
        lv_obj_set_style_text_color(s_spec_lbl, ui_accent_color(), 0);
    }

    if (s_die_box) {
        lv_obj_set_hidden(s_die_box, !single_d6);
        if (single_d6) {
            update_pips((uint8_t)s_vals[0]);
        }
    }

    if (s_big_lbl) {
        lv_label_set_text_fmt(s_big_lbl, "%u", (unsigned)s_total);
        if (single_d6) {
            lv_obj_align(s_big_lbl, LV_ALIGN_RIGHT_MID, -16, -6);
        } else {
            lv_obj_align(s_big_lbl, LV_ALIGN_TOP_MID, 0, 12);
        }
    }

    if (s_detail_lbl) {
        if (s_anim_steps > 0) {
            lv_label_set_text(s_detail_lbl, i18n_str(STR_DICE_ROLLING));
            lv_obj_set_style_text_color(s_detail_lbl, ui_amber_color(), 0);
        } else if (s_qty == 1) {
            lv_label_set_text(s_detail_lbl, i18n_str(STR_DICE_TAP_OK));
            lv_obj_set_style_text_color(s_detail_lbl, ui_text_sub_color(), 0);
        } else {
            char buf[36];
            int pos = 0;
            for (int i = 0; i < s_qty && pos < (int)sizeof(buf) - 6; i++) {
                pos += snprintf(buf + pos, sizeof(buf) - (size_t)pos,
                                i == 0 ? "%u" : "+%u", (unsigned)s_vals[i]);
            }
            lv_label_set_text(s_detail_lbl, buf);
            lv_obj_set_style_text_color(s_detail_lbl, ui_accent_color(), 0);
        }

        if (single_d6) {
            lv_obj_align(s_detail_lbl, LV_ALIGN_BOTTOM_MID, 0, 0);
        } else {
            lv_obj_align(s_detail_lbl, LV_ALIGN_BOTTOM_MID, 0, -4);
        }
    }

    if (s_hist_lbl) {
        if (s_hist_cnt == 0) {
            lv_label_set_text_fmt(s_hist_lbl, "%s: --", i18n_str(STR_DICE_HISTORY));
        } else {
            char buf[36];
            int pos = snprintf(buf, sizeof(buf), "%s:", i18n_str(STR_DICE_HISTORY));
            for (int i = 0; i < s_hist_cnt && pos < (int)sizeof(buf) - 6; i++) {
                pos += snprintf(buf + pos, sizeof(buf) - (size_t)pos, " %u", (unsigned)s_hist[i]);
            }
            lv_label_set_text(s_hist_lbl, buf);
        }
    }
}

static void perform_roll(bool record_history) {
    const uint8_t sides = DIE_FACES[s_face_idx];
    uint16_t sum = 0;
    for (int i = 0; i < s_qty; i++) {
        s_vals[i] = roll_one(sides);
        sum = (uint16_t)(sum + s_vals[i]);
    }
    s_total = sum;
    if (record_history) {
        s_hist[2] = s_hist[1];
        s_hist[1] = s_hist[0];
        s_hist[0] = sum;
        if (s_hist_cnt < 3) s_hist_cnt++;
    }
    refresh_ui();
}

static void roll_timer_cb(lv_timer_t *t) {
    (void)t;
    s_anim_steps--;
    if (s_anim_steps <= 0) {
        s_anim_steps = 0;
        lv_timer_delete(s_roll_timer);
        s_roll_timer = NULL;
        perform_roll(true);
    } else {
        perform_roll(false);
    }
}

static void dice_enter(lv_obj_t *viewport) {
    s_anim_steps = 0;

    lv_obj_t *spec_pill = ui_create_card(viewport, 140, 28, 14, 0);
    lv_obj_align(spec_pill, LV_ALIGN_TOP_MID, 0, 8);
    s_spec_lbl = lv_label_create(spec_pill);
    lv_obj_set_style_text_font(s_spec_lbl, &font_sarasa_14, 0);
    lv_obj_center(s_spec_lbl);

    lv_obj_t *hero = ui_create_card(viewport, 206, 122, 14, 12);
    lv_obj_align(hero, LV_ALIGN_TOP_MID, 0, 44);

    s_die_box = lv_obj_create(hero);
    lv_obj_remove_style_all(s_die_box);
    lv_obj_set_size(s_die_box, 68, 68);
    lv_obj_set_style_radius(s_die_box, 14, 0);
    lv_obj_set_style_bg_color(s_die_box, ui_accent_tint_color(), 0);
    lv_obj_set_style_bg_opa(s_die_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_die_box, 2, 0);
    lv_obj_set_style_border_color(s_die_box, ui_accent_color(), 0);
    lv_obj_align(s_die_box, LV_ALIGN_LEFT_MID, 6, -8);
    lv_obj_set_scrollable(s_die_box, false);

    for (int i = 0; i < 9; i++) {
        const int col = i % 3;
        const int row = i / 3;
        lv_obj_t *pip = lv_obj_create(s_die_box);
        lv_obj_remove_style_all(pip);
        lv_obj_set_size(pip, 11, 11);
        lv_obj_set_style_radius(pip, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(pip, ui_accent_color(), 0);
        lv_obj_set_style_bg_opa(pip, LV_OPA_COVER, 0);
        lv_obj_set_pos(pip, 10 + col * 18, 10 + row * 18);
        s_pips[i] = pip;
    }

    s_big_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_big_lbl, &font_sarasa_48, 0);
    lv_obj_set_style_text_color(s_big_lbl, ui_text_color(), 0);

    s_detail_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_detail_lbl, &font_sarasa_14, 0);

    lv_obj_t *hist_card = ui_create_card(viewport, 206, 40, 10, 0);
    lv_obj_align(hist_card, LV_ALIGN_TOP_MID, 0, 174);
    s_hist_lbl = lv_label_create(hist_card);
    lv_obj_set_style_text_font(s_hist_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_hist_lbl, ui_text_sub_color(), 0);
    lv_obj_center(s_hist_lbl);

    lv_obj_t *hint = lv_label_create(viewport);
    lv_label_set_text(hint, i18n_str(STR_HINT_DICE));
    lv_obj_set_style_text_font(hint, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(hint, ui_text_dim_color(), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -4);

    refresh_ui();
    ui_shell_set_footer_hint(i18n_str(STR_HINT_DICE));
}

static void dice_exit(void) {
    if (s_roll_timer) {
        lv_timer_delete(s_roll_timer);
        s_roll_timer = NULL;
    }
    s_anim_steps = 0;
    s_spec_lbl = NULL;
    s_die_box = NULL;
    for (int i = 0; i < 9; i++) s_pips[i] = NULL;
    s_big_lbl = NULL;
    s_detail_lbl = NULL;
    s_hist_lbl = NULL;
}

static void dice_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
        s_qty = (s_qty % MAX_DICE) + 1;
        perform_roll(false);
        return;
    }
    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP) {
        s_face_idx = (s_face_idx - 1 + DIE_TYPE_COUNT) % DIE_TYPE_COUNT;
        perform_roll(false);
    } else if (btn == BSP_BTN_DOWN) {
        s_face_idx = (s_face_idx + 1) % DIE_TYPE_COUNT;
        perform_roll(false);
    } else if (btn == BSP_BTN_OK) {
        if (s_roll_timer) {
            lv_timer_delete(s_roll_timer);
            s_roll_timer = NULL;
        }
        s_anim_steps = 8;
        s_roll_timer = lv_timer_create(roll_timer_cb, 65, NULL);
    }
}

static void dice_preview(char *buf, size_t len) {
    snprintf(buf, len, "%d×d%u = %u", s_qty, (unsigned)DIE_FACES[s_face_idx], (unsigned)s_total);
}

const ui_app_desc_t g_app_dice = {
    .id = "dice",
    .title_id = STR_APP_DICE,
    .subtitle_id = STR_SUB_DICE,
    .icon = LV_SYMBOL_SHUFFLE,
    .badge_color = 0xEC4899,
    .enter = dice_enter,
    .exit = dice_exit,
    .on_key = dice_on_key,
    .on_tick = NULL,
    .preview = dice_preview,
};
