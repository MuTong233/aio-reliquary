#include "ui_app.h"
#include "ui_theme.h"
#include "i18n.h"
#include <stdbool.h>
#include <stdio.h>

#define PET_STATE_COUNT 5

typedef enum {
    PET_RELAX = 0,
    PET_INTERACT,
    PET_MOVE,
    PET_SIT,
    PET_SLEEP,
} pet_state_t;

static const str_id_t STATE_NAMES[PET_STATE_COUNT] = {
    STR_PETS_RELAX,
    STR_PETS_INTERACT,
    STR_PETS_MOVE,
    STR_PETS_SIT,
    STR_PETS_SLEEP,
};

static int s_state = PET_RELAX;
static lv_obj_t *s_mascot = NULL;
static lv_obj_t *s_eye_l = NULL;
static lv_obj_t *s_eye_r = NULL;
static lv_obj_t *s_zzz_lbl = NULL;
static lv_obj_t *s_state_lbl = NULL;

static void anim_y_cb(void *obj, int32_t y) {
    lv_obj_set_y((lv_obj_t *)obj, y);
}

static void refresh_pet_state(void) {
    const lv_color_t accent = ui_accent_color();
    if (s_state_lbl) {
        lv_label_set_text_fmt(s_state_lbl, "%d/%d · %s",
                              s_state + 1, PET_STATE_COUNT, i18n_str(STATE_NAMES[s_state]));
        lv_obj_set_style_text_color(s_state_lbl, accent, 0);
    }

    if (s_eye_l && s_eye_r) {
        const int32_t eye_h = (s_state == PET_SLEEP) ? 2 : (s_state == PET_INTERACT ? 7 : 5);
        lv_obj_set_height(s_eye_l, eye_h);
        lv_obj_set_height(s_eye_r, eye_h);
        lv_obj_set_style_bg_color(s_eye_l, (s_state == PET_INTERACT) ? accent : ui_text_color(), 0);
        lv_obj_set_style_bg_color(s_eye_r, (s_state == PET_INTERACT) ? accent : ui_text_color(), 0);
    }

    if (s_zzz_lbl) {
        lv_obj_set_hidden(s_zzz_lbl, s_state != PET_SLEEP);
    }

    if (!s_mascot) return;
    lv_anim_delete(s_mascot, anim_y_cb);

    int32_t y_base = 0;
    int32_t y_amp = 5;
    uint32_t dur = 750;
    if (s_state == PET_INTERACT) {
        y_base = -8;
        y_amp = 10;
        dur = 320;
    } else if (s_state == PET_MOVE) {
        y_base = -2;
        y_amp = 6;
        dur = 420;
    } else if (s_state == PET_SIT) {
        y_base = 8;
        y_amp = 2;
        dur = 1100;
    } else if (s_state == PET_SLEEP) {
        y_base = 10;
        y_amp = 2;
        dur = 1400;
    }

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_mascot);
    lv_anim_set_values(&a, y_base, y_base - y_amp);
    lv_anim_set_duration(&a, dur);
    lv_anim_set_playback_duration(&a, dur);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_start(&a);
}

static void pets_enter(lv_obj_t *viewport) {
    const lv_color_t accent = ui_accent_color();

    lv_obj_t *hdr = ui_create_card(viewport, 206, 36, 12, 8);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 8);

    lv_obj_t *title = lv_label_create(hdr);
    lv_label_set_text(title, "PRTS Deskpet");
    lv_obj_set_style_text_font(title, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(title, ui_text_color(), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 2, 0);

    lv_obj_t *badge = lv_obj_create(hdr);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_radius(badge, 7, 0);
    lv_obj_set_style_bg_color(badge, ui_accent_tint_color(), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(badge, 1, 0);
    lv_obj_set_style_border_color(badge, accent, 0);
    lv_obj_set_style_pad_hor(badge, 7, 0);
    lv_obj_align(badge, LV_ALIGN_RIGHT_MID, 0, 0);

    lv_obj_t *badge_lbl = lv_label_create(badge);
    lv_label_set_text(badge_lbl, i18n_str(STR_PETS_STAGE4));
    lv_obj_set_style_text_font(badge_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(badge_lbl, accent, 0);
    lv_obj_center(badge_lbl);

    lv_obj_t *stage = ui_create_card(viewport, 206, 128, 14, 10);
    lv_obj_align(stage, LV_ALIGN_TOP_MID, 0, 52);

    /* Shadow floor ellipse */
    lv_obj_t *shadow = lv_obj_create(stage);
    lv_obj_remove_style_all(shadow);
    lv_obj_set_size(shadow, 64, 10);
    lv_obj_set_style_radius(shadow, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(shadow, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(shadow, LV_OPA_COVER, 0);
    lv_obj_align(shadow, LV_ALIGN_BOTTOM_MID, 0, -6);

    /* Procedural chibi mascot container */
    s_mascot = lv_obj_create(stage);
    lv_obj_remove_style_all(s_mascot);
    lv_obj_set_size(s_mascot, 76, 82);
    lv_obj_align(s_mascot, LV_ALIGN_CENTER, 0, -4);
    lv_obj_set_scrollable(s_mascot, false);

    /* Left & right ears (Amiya/Cautus silhouette homage) */
    lv_obj_t *ear_l = lv_obj_create(s_mascot);
    lv_obj_remove_style_all(ear_l);
    lv_obj_set_size(ear_l, 12, 26);
    lv_obj_set_style_radius(ear_l, 6, 0);
    lv_obj_set_style_bg_color(ear_l, ui_card_sel_color(), 0);
    lv_obj_set_style_bg_opa(ear_l, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(ear_l, 2, 0);
    lv_obj_set_style_border_color(ear_l, accent, 0);
    lv_obj_set_pos(ear_l, 16, 2);

    lv_obj_t *ear_r = lv_obj_create(s_mascot);
    lv_obj_remove_style_all(ear_r);
    lv_obj_set_size(ear_r, 12, 26);
    lv_obj_set_style_radius(ear_r, 6, 0);
    lv_obj_set_style_bg_color(ear_r, ui_card_sel_color(), 0);
    lv_obj_set_style_bg_opa(ear_r, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(ear_r, 2, 0);
    lv_obj_set_style_border_color(ear_r, accent, 0);
    lv_obj_set_pos(ear_r, 48, 2);

    /* Body */
    lv_obj_t *body = lv_obj_create(s_mascot);
    lv_obj_remove_style_all(body);
    lv_obj_set_size(body, 36, 26);
    lv_obj_set_style_radius(body, 10, 0);
    lv_obj_set_style_bg_color(body, ui_accent_tint_color(), 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(body, 2, 0);
    lv_obj_set_style_border_color(body, accent, 0);
    lv_obj_set_pos(body, 20, 52);

    /* Head */
    lv_obj_t *head = lv_obj_create(s_mascot);
    lv_obj_remove_style_all(head);
    lv_obj_set_size(head, 48, 38);
    lv_obj_set_style_radius(head, 16, 0);
    lv_obj_set_style_bg_color(head, ui_card_sel_color(), 0);
    lv_obj_set_style_bg_opa(head, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(head, 2, 0);
    lv_obj_set_style_border_color(head, accent, 0);
    lv_obj_set_pos(head, 14, 20);

    s_eye_l = lv_obj_create(head);
    lv_obj_remove_style_all(s_eye_l);
    lv_obj_set_size(s_eye_l, 5, 5);
    lv_obj_set_style_radius(s_eye_l, 2, 0);
    lv_obj_set_style_bg_opa(s_eye_l, LV_OPA_COVER, 0);
    lv_obj_set_pos(s_eye_l, 12, 16);

    s_eye_r = lv_obj_create(head);
    lv_obj_remove_style_all(s_eye_r);
    lv_obj_set_size(s_eye_r, 5, 5);
    lv_obj_set_style_radius(s_eye_r, 2, 0);
    lv_obj_set_style_bg_opa(s_eye_r, LV_OPA_COVER, 0);
    lv_obj_set_pos(s_eye_r, 27, 16);

    s_zzz_lbl = lv_label_create(stage);
    lv_label_set_text(s_zzz_lbl, "Zzz");
    lv_obj_set_style_text_font(s_zzz_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_zzz_lbl, accent, 0);
    lv_obj_align(s_zzz_lbl, LV_ALIGN_TOP_RIGHT, -12, 8);
    lv_obj_set_hidden(s_zzz_lbl, true);

    lv_obj_t *info = ui_create_card(viewport, 206, 48, 12, 8);
    lv_obj_align(info, LV_ALIGN_TOP_MID, 0, 188);

    s_state_lbl = lv_label_create(info);
    lv_obj_set_style_text_font(s_state_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_state_lbl, LV_ALIGN_TOP_MID, 0, -2);

    lv_obj_t *soon = lv_label_create(info);
    lv_label_set_text(soon, i18n_str(STR_PETS_SOON));
    lv_obj_set_style_text_font(soon, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(soon, ui_text_sub_color(), 0);
    lv_obj_align(soon, LV_ALIGN_BOTTOM_MID, 0, 2);

    refresh_pet_state();
    ui_shell_set_footer_hint(i18n_str(STR_HINT_PETS));
}

static void pets_exit(void) {
    if (s_mascot) {
        lv_anim_delete(s_mascot, anim_y_cb);
        s_mascot = NULL;
    }
    s_eye_l = NULL;
    s_eye_r = NULL;
    s_zzz_lbl = NULL;
    s_state_lbl = NULL;
}

static void pets_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP) {
        s_state = (s_state - 1 + PET_STATE_COUNT) % PET_STATE_COUNT;
        refresh_pet_state();
    } else if (btn == BSP_BTN_DOWN) {
        s_state = (s_state + 1) % PET_STATE_COUNT;
        refresh_pet_state();
    } else if (btn == BSP_BTN_OK) {
        s_state = (s_state == PET_INTERACT) ? PET_RELAX : PET_INTERACT;
        refresh_pet_state();
    }
}

static void pets_preview(char *buf, size_t len) {
    snprintf(buf, len, "%s", i18n_str(STATE_NAMES[s_state]));
}

const ui_app_desc_t g_app_pets = {
    .id = "pets",
    .title_id = STR_APP_PETS,
    .subtitle_id = STR_SUB_PETS,
    .icon = LV_SYMBOL_HOME,
    .badge_color = 0xF472B6,
    .enter = pets_enter,
    .exit = pets_exit,
    .on_key = pets_on_key,
    .on_tick = NULL,
    .preview = pets_preview,
};
