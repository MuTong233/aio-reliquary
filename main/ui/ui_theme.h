#pragma once

#include "app_settings.h"
#include "fonts.h"
#include "lvgl.h"

#define UI_SCREEN_W   240
#define UI_SCREEN_H   320
#define UI_STATUS_H   40
#define UI_VIEWPORT_Y 40
#define UI_VIEWPORT_H 246
#define UI_FOOTER_Y   286
#define UI_FOOTER_H   34

static inline bool ui_is_dark(void) {
    return app_settings_get()->dark_mode != 0U;
}

static inline lv_color_t ui_bg_color(void) {
    return lv_color_hex(ui_is_dark() ? 0x090C12 : 0xF1F5F9);
}

static inline lv_color_t ui_status_bg_color(void) {
    return lv_color_hex(ui_is_dark() ? 0x0F1522 : 0xFFFFFF);
}

static inline lv_color_t ui_card_color(void) {
    return lv_color_hex(ui_is_dark() ? 0x131A28 : 0xFFFFFF);
}

static inline lv_color_t ui_card_sel_color(void) {
    return lv_color_hex(ui_is_dark() ? 0x1B263B : 0xE2E8F0);
}

static inline lv_color_t ui_track_color(void) {
    return lv_color_hex(ui_is_dark() ? 0x1E293B : 0xCBD5E1);
}

static inline lv_color_t ui_border_color(void) {
    return lv_color_hex(ui_is_dark() ? 0x24324A : 0xCBD5E1);
}

static inline lv_color_t ui_text_color(void) {
    return lv_color_hex(ui_is_dark() ? 0xF8FAFC : 0x0F172A);
}

static inline lv_color_t ui_text_body_color(void) {
    return lv_color_hex(ui_is_dark() ? 0xCBD5E1 : 0x334155);
}

static inline lv_color_t ui_text_sub_color(void) {
    return lv_color_hex(ui_is_dark() ? 0x94A3B8 : 0x475569);
}

static inline lv_color_t ui_text_dim_color(void) {
    return lv_color_hex(ui_is_dark() ? 0x64748B : 0x64748B);
}

static inline lv_color_t ui_green_color(void) {
    return lv_color_hex(ui_is_dark() ? 0x4ADE80 : 0x16A34A);
}

static inline lv_color_t ui_amber_color(void) {
    return lv_color_hex(ui_is_dark() ? 0xFBBF24 : 0xD97706);
}

static inline lv_color_t ui_red_color(void) {
    return lv_color_hex(ui_is_dark() ? 0xF87171 : 0xDC2626);
}

static inline lv_color_t ui_blue_color(void) {
    return lv_color_hex(ui_is_dark() ? 0x38BDF8 : 0x0284C7);
}

static inline lv_color_t ui_violet_color(void) {
    return lv_color_hex(ui_is_dark() ? 0xA78BFA : 0x7C3AED);
}

static inline lv_color_t ui_accent_color(void) {
    return lv_color_hex(app_settings_accent_hex());
}

static inline lv_color_t ui_accent_tint_color(void) {
    return lv_color_hex(app_settings_accent_tint_hex());
}

static inline void ui_style_screen(lv_obj_t *scr) {
    lv_obj_set_style_bg_color(scr, ui_bg_color(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(scr, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(scr, false);
}

static inline lv_obj_t *ui_create_card(lv_obj_t *parent, int32_t w, int32_t h,
                                       int32_t radius, int32_t pad) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_radius(card, radius, 0);
    lv_obj_set_style_bg_color(card, ui_card_color(), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, ui_border_color(), 0);
    lv_obj_set_style_pad_all(card, pad, 0);
    lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(card, false);
    return card;
}

static inline lv_obj_t *ui_create_icon_badge(lv_obj_t *parent, const char *symbol,
                                             uint32_t icon_hex, int32_t size) {
    const uint32_t r = (icon_hex >> 16) & 0xFFU;
    const uint32_t g = (icon_hex >> 8) & 0xFFU;
    const uint32_t b = icon_hex & 0xFFU;
    uint32_t bg_hex;
    uint32_t fg_hex = icon_hex;

    if (ui_is_dark()) {
        bg_hex = (((r / 5U) + 12U) << 16) | (((g / 5U) + 16U) << 8) | ((b / 5U) + 26U);
    } else {
        bg_hex = (((r + 255U * 4U) / 5U) << 16) |
                 (((g + 255U * 4U) / 5U) << 8) |
                 ((b + 255U * 4U) / 5U);
        fg_hex = (((r * 3U) / 4U) << 16) | (((g * 3U) / 4U) << 8) | ((b * 3U) / 4U);
    }

    lv_obj_t *badge = lv_obj_create(parent);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, size, size);
    lv_obj_set_style_radius(badge, 9, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(badge, false);

    lv_obj_t *lbl = lv_label_create(badge);
    lv_label_set_text(lbl, symbol ? symbol : "");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(fg_hex), 0);
    lv_obj_center(lbl);
    return badge;
}
