#include "ui_app.h"
#include "ui_theme.h"
#include "i18n.h"
#include "profile_store.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

static int s_sel = 0;

static lv_obj_t *s_prev_name = NULL;
static lv_obj_t *s_prev_mood_pill = NULL;
static lv_obj_t *s_prev_mood_lbl = NULL;
static lv_obj_t *s_prev_title = NULL;
static lv_obj_t *s_prev_sub = NULL;

static lv_obj_t *s_style_pill = NULL;
static lv_obj_t *s_style_lbl = NULL;
static lv_obj_t *s_line_pill = NULL;
static lv_obj_t *s_line_lbl = NULL;

static lv_obj_t *s_list = NULL;
static lv_obj_t *s_rows[MOOD_PRESET_COUNT];
static lv_obj_t *s_row_dots[MOOD_PRESET_COUNT];
static lv_obj_t *s_row_names[MOOD_PRESET_COUNT];
static lv_obj_t *s_row_marks[MOOD_PRESET_COUNT];

static const char *style_name_str(uint8_t style) {
    static const str_id_t ids[HOME3_STYLE_COUNT] = {
        STR_MOOD_STYLE_SPLIT,
        STR_MOOD_STYLE_CARD,
        STR_MOOD_STYLE_PET,
    };
    return i18n_str(ids[style < HOME3_STYLE_COUNT ? style : 0U]);
}

static uint32_t mood_tint_hex(uint32_t hex) {
    const uint32_t r = (hex >> 16) & 0xFFU;
    const uint32_t g = (hex >> 8) & 0xFFU;
    const uint32_t b = hex & 0xFFU;
    if (ui_is_dark()) {
        return (((r / 5U) + 12U) << 16) | (((g / 5U) + 16U) << 8) | ((b / 5U) + 26U);
    }
    return (((r + 255U * 4U) / 5U) << 16) |
           (((g + 255U * 4U) / 5U) << 8) |
           ((b + 255U * 4U) / 5U);
}

static void refresh_preview_and_pills(void) {
    user_profile_t prof;
    profile_store_copy(&prof);
    const mood_preset_t *mp = profile_mood_preset((uint8_t)s_sel);
    const lv_color_t mcol = lv_color_hex(mp->color_hex);
    const lv_color_t mbg = lv_color_hex(mood_tint_hex(mp->color_hex));
    const lv_color_t accent = ui_accent_color();

    if (s_prev_name) lv_label_set_text(s_prev_name, prof.name);
    if (s_prev_mood_pill) {
        lv_obj_set_style_bg_color(s_prev_mood_pill, mbg, 0);
        lv_obj_set_style_border_color(s_prev_mood_pill, mcol, 0);
    }
    if (s_prev_mood_lbl) {
        lv_label_set_text_fmt(s_prev_mood_lbl, "%s %s", mp->icon, i18n_str(mp->name_id));
        lv_obj_set_style_text_color(s_prev_mood_lbl, mcol, 0);
    }
    if (s_prev_title) {
        lv_label_set_text(s_prev_title, prof.title[0] ? prof.title : "--");
    }
    if (s_prev_sub) {
        const char *sub = i18n_str(mp->tag_id);
        if (prof.show_contact && prof.contact[0]) {
            sub = prof.contact;
        } else if (prof.mood_note[0]) {
            sub = prof.mood_note;
        }
        lv_label_set_text(s_prev_sub, sub);
    }

    if (s_style_lbl) {
        lv_label_set_text(s_style_lbl, style_name_str(prof.home3_style));
        lv_obj_set_style_text_color(s_style_lbl, accent, 0);
    }
    if (s_style_pill) {
        lv_obj_set_style_bg_color(s_style_pill, ui_accent_tint_color(), 0);
        lv_obj_set_style_border_color(s_style_pill, accent, 0);
    }
    if (s_line_lbl) {
        lv_label_set_text(s_line_lbl, i18n_str(prof.show_contact ? STR_MOOD_SHOW_HANDLE : STR_MOOD_SHOW_NOTE));
        lv_obj_set_style_text_color(s_line_lbl, ui_text_body_color(), 0);
    }
    if (s_line_pill) {
        lv_obj_set_style_bg_color(s_line_pill, ui_card_color(), 0);
        lv_obj_set_style_border_color(s_line_pill, ui_border_color(), 0);
    }
}

static void refresh_rows(bool scroll_to_sel) {
    user_profile_t prof;
    profile_store_copy(&prof);
    const lv_color_t accent = ui_accent_color();

    for (int i = 0; i < (int)MOOD_PRESET_COUNT; i++) {
        if (!s_rows[i]) continue;
        const bool sel = (i == s_sel);
        const bool active = (i == (int)prof.mood_id);
        const mood_preset_t *mp = profile_mood_preset((uint8_t)i);
        const lv_color_t mcol = lv_color_hex(mp->color_hex);

        lv_obj_set_style_bg_color(s_rows[i], sel ? ui_card_sel_color() : ui_card_color(), 0);
        lv_obj_set_style_border_color(s_rows[i], sel ? accent : ui_border_color(), 0);
        if (s_row_dots[i]) lv_obj_set_style_text_color(s_row_dots[i], mcol, 0);
        if (s_row_names[i]) {
            lv_obj_set_style_text_color(s_row_names[i],
                                        sel ? ui_text_color() : ui_text_body_color(), 0);
        }
        if (s_row_marks[i]) {
            lv_label_set_text(s_row_marks[i], active ? LV_SYMBOL_OK : "");
            lv_obj_set_style_text_color(s_row_marks[i], accent, 0);
        }
    }

    if (scroll_to_sel && s_list && s_sel >= 0 && s_sel < (int)MOOD_PRESET_COUNT && s_rows[s_sel]) {
        lv_obj_scroll_to_view(s_rows[s_sel], LV_ANIM_ON);
    }
}

static void mood_enter(lv_obj_t *viewport) {
    user_profile_t prof;
    profile_store_copy(&prof);
    s_sel = (int)prof.mood_id;
    if (s_sel < 0 || s_sel >= (int)MOOD_PRESET_COUNT) s_sel = 0;

    /* Live Home3 Preview Card */
    lv_obj_t *prev_card = ui_create_card(viewport, 208, 72, 12, 8);
    lv_obj_align(prev_card, LV_ALIGN_TOP_MID, 0, 4);

    s_prev_name = lv_label_create(prev_card);
    lv_obj_set_width(s_prev_name, 102);
    lv_label_set_long_mode(s_prev_name, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(s_prev_name, &font_sarasa_18, 0);
    lv_obj_set_style_text_color(s_prev_name, ui_text_color(), 0);
    lv_obj_align(s_prev_name, LV_ALIGN_TOP_LEFT, 2, -1);

    s_prev_mood_pill = lv_obj_create(prev_card);
    lv_obj_remove_style_all(s_prev_mood_pill);
    lv_obj_set_size(s_prev_mood_pill, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_radius(s_prev_mood_pill, 7, 0);
    lv_obj_set_style_bg_opa(s_prev_mood_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_prev_mood_pill, 1, 0);
    lv_obj_set_style_pad_hor(s_prev_mood_pill, 6, 0);
    lv_obj_align(s_prev_mood_pill, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_set_scrollable(s_prev_mood_pill, false);

    s_prev_mood_lbl = lv_label_create(s_prev_mood_pill);
    lv_obj_set_style_text_font(s_prev_mood_lbl, &font_sarasa_14, 0);
    lv_obj_center(s_prev_mood_lbl);

    s_prev_title = lv_label_create(prev_card);
    lv_obj_set_width(s_prev_title, 188);
    lv_label_set_long_mode(s_prev_title, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(s_prev_title, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_prev_title, ui_accent_color(), 0);
    lv_obj_set_pos(s_prev_title, 2, 24);

    s_prev_sub = lv_label_create(prev_card);
    lv_obj_set_width(s_prev_sub, 188);
    lv_label_set_long_mode(s_prev_sub, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(s_prev_sub, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_prev_sub, ui_text_sub_color(), 0);
    lv_obj_set_pos(s_prev_sub, 2, 41);

    /* Home3 Customization Strip */
    lv_obj_t *cfg_bar = lv_obj_create(viewport);
    lv_obj_remove_style_all(cfg_bar);
    lv_obj_set_size(cfg_bar, 208, 22);
    lv_obj_align(cfg_bar, LV_ALIGN_TOP_MID, 0, 80);
    lv_obj_set_scrollable(cfg_bar, false);

    s_style_pill = lv_obj_create(cfg_bar);
    lv_obj_remove_style_all(s_style_pill);
    lv_obj_set_size(s_style_pill, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_radius(s_style_pill, 7, 0);
    lv_obj_set_style_bg_opa(s_style_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_style_pill, 1, 0);
    lv_obj_set_style_pad_hor(s_style_pill, 8, 0);
    lv_obj_align(s_style_pill, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_scrollable(s_style_pill, false);

    s_style_lbl = lv_label_create(s_style_pill);
    lv_obj_set_style_text_font(s_style_lbl, &font_sarasa_14, 0);
    lv_obj_center(s_style_lbl);

    s_line_pill = lv_obj_create(cfg_bar);
    lv_obj_remove_style_all(s_line_pill);
    lv_obj_set_size(s_line_pill, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_radius(s_line_pill, 7, 0);
    lv_obj_set_style_bg_opa(s_line_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_line_pill, 1, 0);
    lv_obj_set_style_pad_hor(s_line_pill, 8, 0);
    lv_obj_align(s_line_pill, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_scrollable(s_line_pill, false);

    s_line_lbl = lv_label_create(s_line_pill);
    lv_obj_set_style_text_font(s_line_lbl, &font_sarasa_14, 0);
    lv_obj_center(s_line_lbl);

    /* Scrollable Mood Preset List */
    s_list = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, 208, 146);
    lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, 106);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 5, 0);
    lv_obj_set_style_pad_bottom(s_list, 6, 0);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(s_list, true);

    for (int i = 0; i < (int)MOOD_PRESET_COUNT; i++) {
        const mood_preset_t *mp = profile_mood_preset((uint8_t)i);
        lv_obj_t *row = ui_create_card(s_list, 208, 34, 9, 0);

        lv_obj_t *dot = lv_label_create(row);
        lv_label_set_text(dot, mp->icon);
        lv_obj_set_style_text_font(dot, &font_sarasa_14, 0);
        lv_obj_align(dot, LV_ALIGN_LEFT_MID, 10, 0);

        lv_obj_t *name = lv_label_create(row);
        lv_label_set_text(name, i18n_str(mp->name_id));
        lv_obj_set_style_text_font(name, &font_sarasa_14, 0);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 30, 0);

        lv_obj_t *mark = lv_label_create(row);
        lv_label_set_text(mark, "");
        lv_obj_set_style_text_font(mark, &lv_font_montserrat_14, 0);
        lv_obj_align(mark, LV_ALIGN_RIGHT_MID, -10, 0);

        s_rows[i] = row;
        s_row_dots[i] = dot;
        s_row_names[i] = name;
        s_row_marks[i] = mark;
    }

    refresh_preview_and_pills();
    refresh_rows(true);
    ui_shell_set_footer_hint(i18n_str(STR_HINT_MOOD));
}

static void mood_exit(void) {
    s_prev_name = NULL;
    s_prev_mood_pill = NULL;
    s_prev_mood_lbl = NULL;
    s_prev_title = NULL;
    s_prev_sub = NULL;
    s_style_pill = NULL;
    s_style_lbl = NULL;
    s_line_pill = NULL;
    s_line_lbl = NULL;
    s_list = NULL;
    for (int i = 0; i < (int)MOOD_PRESET_COUNT; i++) {
        s_rows[i] = NULL;
        s_row_dots[i] = NULL;
        s_row_names[i] = NULL;
        s_row_marks[i] = NULL;
    }
}

static void mood_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (btn == BSP_BTN_OK && ev == BSP_BTN_DOUBLE) {
        user_profile_t prof;
        profile_store_copy(&prof);
        profile_store_set_home3_style((uint8_t)((prof.home3_style + 1U) % HOME3_STYLE_COUNT));
        profile_store_save();
        refresh_preview_and_pills();
        return;
    }

    if (ev == BSP_BTN_LONG && (btn == BSP_BTN_UP || btn == BSP_BTN_DOWN)) {
        user_profile_t prof;
        profile_store_copy(&prof);
        profile_store_set_show_contact(!prof.show_contact);
        profile_store_save();
        refresh_preview_and_pills();
        return;
    }

    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP) {
        s_sel = (s_sel - 1 + (int)MOOD_PRESET_COUNT) % (int)MOOD_PRESET_COUNT;
        refresh_preview_and_pills();
        refresh_rows(true);
    } else if (btn == BSP_BTN_DOWN) {
        s_sel = (s_sel + 1) % (int)MOOD_PRESET_COUNT;
        refresh_preview_and_pills();
        refresh_rows(true);
    } else if (btn == BSP_BTN_OK) {
        profile_store_set_mood((uint8_t)s_sel);
        profile_store_save();
        refresh_preview_and_pills();
        refresh_rows(false);
    }
}

static void mood_preview(char *buf, size_t len) {
    user_profile_t prof;
    profile_store_copy(&prof);
    const mood_preset_t *mp = profile_mood_preset(prof.mood_id);
    snprintf(buf, len, "%s %s", mp->icon, i18n_str(mp->name_id));
}

const ui_app_desc_t g_app_mood = {
    .id = "mood",
    .title_id = STR_APP_MOOD,
    .subtitle_id = STR_SUB_MOOD,
    .icon = LV_SYMBOL_EDIT,
    .badge_color = 0xF472B6,
    .enter = mood_enter,
    .exit = mood_exit,
    .on_key = mood_on_key,
    .on_tick = NULL,
    .preview = mood_preview,
    .on_back = NULL,
};
