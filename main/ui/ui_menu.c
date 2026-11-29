#include "ui_app.h"
#include "ui_theme.h"
#include "i18n.h"
#include <stdio.h>

static const ui_app_desc_t *const APPS[] = {
    &g_app_calendar,
    &g_app_recorder,
    &g_app_midi,
    &g_app_gallery,
    &g_app_stopwatch,
    &g_app_countdown,
    &g_app_dice,
    &g_app_pong,
    &g_app_totp,
    &g_app_pets,
    &g_app_showcase,
    &g_app_documents,
    &g_app_mood,
    &g_app_system,
    &g_app_settings,
};
#define APP_COUNT ((int)(sizeof(APPS) / sizeof(APPS[0])))

#define CARD_H_IDLE    48
#define CARD_H_SEL     58
#define CARD_GAP       8
#define LIST_PAD_TOP   10
#define LIST_PAD_BOT   14
#define RAIL_H         180
#define THUMB_H        30

static int s_selected = 0;

static bool s_styles_inited = false;
static lv_style_t s_st_card;
static lv_style_t s_st_card_sel;
static lv_style_t s_st_bar;
static lv_style_t s_st_bar_sel;
static lv_style_t s_st_title;
static lv_style_t s_st_title_sel;
static lv_style_t s_st_prev;
static lv_style_t s_st_prev_sel;
static lv_style_t s_st_chev;
static lv_style_t s_st_chev_sel;

static lv_obj_t *s_list;
static lv_obj_t *s_cards[APP_COUNT];
static lv_obj_t *s_bars[APP_COUNT];
static lv_obj_t *s_titles[APP_COUNT];
static lv_obj_t *s_previews[APP_COUNT];
static lv_obj_t *s_chevrons[APP_COUNT];
static lv_obj_t *s_thumb;

static void anim_h_cb(void *obj, int32_t h) {
    lv_obj_set_height((lv_obj_t *)obj, h);
}

static void anim_y_cb(void *obj, int32_t y) {
    lv_obj_set_y((lv_obj_t *)obj, y);
}

static void sync_menu_styles(void) {
    if (!s_styles_inited) {
        lv_style_init(&s_st_card);
        lv_style_init(&s_st_card_sel);
        lv_style_init(&s_st_bar);
        lv_style_init(&s_st_bar_sel);
        lv_style_init(&s_st_title);
        lv_style_init(&s_st_title_sel);
        lv_style_init(&s_st_prev);
        lv_style_init(&s_st_prev_sel);
        lv_style_init(&s_st_chev);
        lv_style_init(&s_st_chev_sel);
        s_styles_inited = true;
    }

    const lv_color_t accent = ui_accent_color();

    lv_style_set_radius(&s_st_card, 12);
    lv_style_set_bg_opa(&s_st_card, LV_OPA_COVER);
    lv_style_set_bg_color(&s_st_card, ui_card_color());
    lv_style_set_border_width(&s_st_card, 1);
    lv_style_set_border_color(&s_st_card, ui_border_color());

    lv_style_set_bg_color(&s_st_card_sel, ui_card_sel_color());
    lv_style_set_border_color(&s_st_card_sel, accent);

    lv_style_set_radius(&s_st_bar, 2);
    lv_style_set_bg_opa(&s_st_bar, LV_OPA_TRANSP);
    lv_style_set_bg_color(&s_st_bar, accent);
    lv_style_set_bg_opa(&s_st_bar_sel, LV_OPA_COVER);

    lv_style_set_text_font(&s_st_title, &font_sarasa_18);
    lv_style_set_text_color(&s_st_title, ui_text_body_color());
    lv_style_set_text_color(&s_st_title_sel, ui_text_color());

    lv_style_set_text_font(&s_st_prev, &font_sarasa_14);
    lv_style_set_text_color(&s_st_prev, ui_text_sub_color());
    lv_style_set_text_color(&s_st_prev_sel, accent);

    lv_style_set_text_font(&s_st_chev, &font_sarasa_14);
    lv_style_set_text_color(&s_st_chev, ui_text_dim_color());
    lv_style_set_text_color(&s_st_chev_sel, accent);
}

int ui_menu_app_count(void) {
    return APP_COUNT;
}

const ui_app_desc_t *ui_menu_get_app(int idx) {
    if (idx < 0 || idx >= APP_COUNT) return NULL;
    return APPS[idx];
}

static void refresh_previews(void) {
    char buf[32];
    for (int i = 0; i < APP_COUNT; i++) {
        if (!s_previews[i]) continue;
        buf[0] = '\0';
        if (APPS[i]->preview) {
            APPS[i]->preview(buf, sizeof(buf));
        } else {
            snprintf(buf, sizeof(buf), "%s", i18n_str(APPS[i]->subtitle_id));
        }
        lv_label_set_text(s_previews[i], buf);
    }
}

static void update_selection(bool animate) {
    const lv_color_t accent = ui_accent_color();

    for (int i = 0; i < APP_COUNT; i++) {
        if (!s_cards[i]) continue;
        const bool sel = (i == s_selected);
        const int32_t target_h = sel ? CARD_H_SEL : CARD_H_IDLE;

        lv_obj_set_state(s_cards[i], LV_STATE_CHECKED, sel);
        lv_obj_set_state(s_bars[i], LV_STATE_CHECKED, sel);
        lv_obj_set_state(s_titles[i], LV_STATE_CHECKED, sel);
        lv_obj_set_state(s_previews[i], LV_STATE_CHECKED, sel);
        lv_obj_set_state(s_chevrons[i], LV_STATE_CHECKED, sel);
        lv_label_set_long_mode(s_titles[i], sel ? LV_LABEL_LONG_SCROLL_CIRCULAR : LV_LABEL_LONG_DOT);
        lv_label_set_long_mode(s_previews[i], sel ? LV_LABEL_LONG_SCROLL_CIRCULAR : LV_LABEL_LONG_DOT);

        lv_anim_delete(s_cards[i], anim_h_cb);
        if (animate) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, s_cards[i]);
            lv_anim_set_values(&a, lv_obj_get_height(s_cards[i]), target_h);
            lv_anim_set_duration(&a, 150);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
            lv_anim_set_exec_cb(&a, anim_h_cb);
            lv_anim_start(&a);
        } else {
            lv_obj_set_height(s_cards[i], target_h);
        }
    }

    if (s_list) {
        int32_t item_y = LIST_PAD_TOP + s_selected * (CARD_H_IDLE + CARD_GAP);
        int32_t scroll_y = item_y - (UI_VIEWPORT_H / 2) + (CARD_H_SEL / 2);
        const int32_t total_h = LIST_PAD_TOP + LIST_PAD_BOT +
                                (APP_COUNT - 1) * CARD_H_IDLE + CARD_H_SEL +
                                (APP_COUNT - 1) * CARD_GAP;
        const int32_t max_scroll = total_h > UI_VIEWPORT_H ? (total_h - UI_VIEWPORT_H) : 0;
        if (scroll_y < 0) scroll_y = 0;
        if (scroll_y > max_scroll) scroll_y = max_scroll;
        lv_obj_scroll_to_y(s_list, scroll_y, animate ? LV_ANIM_ON : LV_ANIM_OFF);
    }

    if (s_thumb) {
        const int32_t max_y = RAIL_H - THUMB_H;
        const int32_t target_y = (APP_COUNT > 1) ? (s_selected * max_y) / (APP_COUNT - 1) : 0;
        lv_obj_set_style_bg_color(s_thumb, accent, 0);
        lv_anim_delete(s_thumb, anim_y_cb);
        if (animate) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, s_thumb);
            lv_anim_set_values(&a, lv_obj_get_y(s_thumb), target_y);
            lv_anim_set_duration(&a, 150);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
            lv_anim_set_exec_cb(&a, anim_y_cb);
            lv_anim_start(&a);
        } else {
            lv_obj_set_y(s_thumb, target_y);
        }
    }
}

void ui_menu_enter(lv_obj_t *viewport) {
    sync_menu_styles();

    s_list = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, 228, UI_VIEWPORT_H);
    lv_obj_set_pos(s_list, 0, 0);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_top(s_list, LIST_PAD_TOP, 0);
    lv_obj_set_style_pad_bottom(s_list, LIST_PAD_BOT, 0);
    lv_obj_set_style_pad_left(s_list, 14, 0);
    lv_obj_set_style_pad_right(s_list, 8, 0);
    lv_obj_set_style_pad_row(s_list, CARD_GAP, 0);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(s_list, true);

    for (int i = 0; i < APP_COUNT; i++) {
        lv_obj_t *card = lv_obj_create(s_list);
        lv_obj_remove_style_all(card);
        lv_obj_set_size(card, 202, CARD_H_IDLE);
        lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_scrollable(card, false);
        lv_obj_add_style(card, &s_st_card, 0);
        lv_obj_add_style(card, &s_st_card_sel, LV_STATE_CHECKED);

        lv_obj_t *bar = lv_obj_create(card);
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar, 3, 26);
        lv_obj_align(bar, LV_ALIGN_LEFT_MID, 6, 0);
        lv_obj_add_style(bar, &s_st_bar, 0);
        lv_obj_add_style(bar, &s_st_bar_sel, LV_STATE_CHECKED);

        lv_obj_t *badge = ui_create_icon_badge(card, APPS[i]->icon, APPS[i]->badge_color, 32);
        lv_obj_align(badge, LV_ALIGN_LEFT_MID, 14, 0);

        lv_obj_t *title = lv_label_create(card);
        lv_obj_set_width(title, 124);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        lv_label_set_text(title, i18n_str(APPS[i]->title_id));
        lv_obj_align(title, LV_ALIGN_TOP_LEFT, 54, 6);
        lv_obj_add_style(title, &s_st_title, 0);
        lv_obj_add_style(title, &s_st_title_sel, LV_STATE_CHECKED);

        lv_obj_t *prev = lv_label_create(card);
        lv_obj_set_width(prev, 124);
        lv_label_set_long_mode(prev, LV_LABEL_LONG_DOT);
        lv_label_set_text(prev, "");
        lv_obj_align(prev, LV_ALIGN_BOTTOM_LEFT, 54, -6);
        lv_obj_add_style(prev, &s_st_prev, 0);
        lv_obj_add_style(prev, &s_st_prev_sel, LV_STATE_CHECKED);

        lv_obj_t *chev = lv_label_create(card);
        lv_label_set_text(chev, "→");
        lv_obj_align(chev, LV_ALIGN_RIGHT_MID, -10, 0);
        lv_obj_add_style(chev, &s_st_chev, 0);
        lv_obj_add_style(chev, &s_st_chev_sel, LV_STATE_CHECKED);

        s_cards[i] = card;
        s_bars[i] = bar;
        s_titles[i] = title;
        s_previews[i] = prev;
        s_chevrons[i] = chev;
    }

    lv_obj_t *rail = lv_obj_create(viewport);
    lv_obj_remove_style_all(rail);
    lv_obj_set_size(rail, 3, RAIL_H);
    lv_obj_set_style_radius(rail, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(rail, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(rail, LV_OPA_COVER, 0);
    lv_obj_align(rail, LV_ALIGN_RIGHT_MID, -5, 0);

    s_thumb = lv_obj_create(rail);
    lv_obj_remove_style_all(s_thumb);
    lv_obj_set_size(s_thumb, 3, THUMB_H);
    lv_obj_set_style_radius(s_thumb, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_thumb, LV_OPA_COVER, 0);

    refresh_previews();
    update_selection(false);
}

void ui_menu_exit(void) {
    for (int i = 0; i < APP_COUNT; i++) {
        if (s_cards[i]) {
            lv_anim_delete(s_cards[i], anim_h_cb);
        }
        s_cards[i] = NULL;
        s_bars[i] = NULL;
        s_titles[i] = NULL;
        s_previews[i] = NULL;
        s_chevrons[i] = NULL;
    }
    if (s_thumb) {
        lv_anim_delete(s_thumb, anim_y_cb);
        s_thumb = NULL;
    }
    s_list = NULL;
}

void ui_menu_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP) {
        s_selected = (s_selected - 1 + APP_COUNT) % APP_COUNT;
        update_selection(true);
    } else if (btn == BSP_BTN_DOWN) {
        s_selected = (s_selected + 1) % APP_COUNT;
        update_selection(true);
    } else if (btn == BSP_BTN_OK) {
        ui_shell_open_app(s_selected);
    }
}

void ui_menu_on_tick(void) {
    refresh_previews();
}
