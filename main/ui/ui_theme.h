#pragma once

#include "app_settings.h"
#include "fonts.h"
#include "lvgl.h"

#define UI_BG        0x090C12
#define UI_STATUS_BG 0x0F1522
#define UI_CARD      0x131A28
#define UI_CARD_SEL  0x1B263B
#define UI_TRACK     0x1E293B
#define UI_BORDER    0x24324A

#define UI_TEXT      0xF8FAFC
#define UI_TEXT_BODY 0xCBD5E1
#define UI_TEXT_SUB  0x94A3B8
#define UI_TEXT_DIM  0x64748B

#define UI_GREEN     0x4ADE80
#define UI_AMBER     0xFBBF24
#define UI_RED       0xF87171
#define UI_BLUE      0x38BDF8
#define UI_VIOLET    0xA78BFA

#define UI_SCREEN_W   240
#define UI_SCREEN_H   320
#define UI_STATUS_H   40
#define UI_VIEWPORT_Y 40
#define UI_VIEWPORT_H 246
#define UI_FOOTER_Y   286
#define UI_FOOTER_H   34

static inline lv_color_t ui_accent_color(void) {
    return lv_color_hex(app_settings_accent_hex());
}

static inline lv_color_t ui_accent_tint_color(void) {
    return lv_color_hex(app_settings_accent_tint_hex());
}

static inline void ui_style_screen(lv_obj_t *scr) {
    lv_obj_set_style_bg_color(scr, lv_color_hex(UI_BG), 0);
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
    lv_obj_set_style_bg_color(card, lv_color_hex(UI_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(UI_BORDER), 0);
    lv_obj_set_style_pad_all(card, pad, 0);
    lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(card, false);
    return card;
}

static inline lv_obj_t *ui_create_icon_badge(lv_obj_t *parent, const char *symbol,
                                             uint32_t icon_hex, uint32_t bg_hex,
                                             int32_t size) {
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
    lv_obj_set_style_text_color(lbl, lv_color_hex(icon_hex), 0);
    lv_obj_center(lbl);
    return badge;
}
