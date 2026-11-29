#include "ui_app.h"
#include "ui_theme.h"
#include "app_settings.h"
#include "character_pack.h"
#include "i18n.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define DOC_MAX_ITEMS        12
#define DOC_SCROLL_STEP_PX   56
#define DOC_TOP_PAUSE_TKS    38U  /* ~3.0 s pause at top (80 ms tick) */
#define DOC_BOT_PAUSE_TKS    25U  /* ~2.0 s pause at bottom before loop */

typedef enum {
    DOC_VIEW_LIST = 0,
    DOC_VIEW_READ,
} doc_view_t;

typedef enum {
    DOC_SCROLL_PAUSE_TOP = 0,
    DOC_SCROLL_DOWN,
    DOC_SCROLL_PAUSE_BOT,
} doc_scroll_phase_t;

static doc_view_t s_view = DOC_VIEW_LIST;
static int s_sel_idx = 0;
static bool s_auto_scroll = false;
static doc_scroll_phase_t s_scroll_phase = DOC_SCROLL_PAUSE_TOP;
static uint16_t s_scroll_ticks = 0U;
static int32_t s_last_pct = -1;

static lv_obj_t *s_list_pane = NULL;
static lv_obj_t *s_list = NULL;
static lv_obj_t *s_rows[DOC_MAX_ITEMS];
static lv_obj_t *s_row_nums[DOC_MAX_ITEMS];
static lv_obj_t *s_row_titles[DOC_MAX_ITEMS];
static lv_obj_t *s_row_tags[DOC_MAX_ITEMS];

static lv_obj_t *s_read_pane = NULL;
static lv_obj_t *s_read_title = NULL;
static lv_obj_t *s_read_tag = NULL;
static lv_obj_t *s_read_pill = NULL;
static lv_obj_t *s_read_pct_lbl = NULL;
static lv_obj_t *s_read_body = NULL;
static lv_obj_t *s_read_txt = NULL;

static lv_timer_t *s_ui_timer = NULL;

static uint8_t cur_lang_idx(void) {
    const uint8_t l = app_settings_get()->language;
    return (l < LANG_COUNT) ? l : 0U;
}

static void refresh_read_badge(void) {
    if (!s_read_pill || !s_read_pct_lbl || !s_read_body) return;
    const lv_color_t accent = ui_accent_color();
    const int32_t top = lv_obj_get_scroll_y(s_read_body);
    const int32_t bot = lv_obj_get_scroll_bottom(s_read_body);
    const int32_t total = (top > 0 ? top : 0) + (bot > 0 ? bot : 0);
    int32_t pct = 100;
    if (total > 0) {
        pct = ((top > 0 ? top : 0) * 100) / total;
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
    } else {
        pct = 0;
    }

    const int32_t key = (pct << 1) | (s_auto_scroll ? 1 : 0);
    if (key == s_last_pct) return;
    s_last_pct = key;

    if (s_auto_scroll) {
        lv_label_set_text_fmt(s_read_pct_lbl, "%s %ld%%", i18n_str(STR_DOC_AUTO), (long)pct);
        lv_obj_set_style_bg_color(s_read_pill, ui_accent_tint_color(), 0);
        lv_obj_set_style_border_color(s_read_pill, accent, 0);
        lv_obj_set_style_text_color(s_read_pct_lbl, accent, 0);
    } else {
        lv_label_set_text_fmt(s_read_pct_lbl, "%ld%%", (long)pct);
        lv_obj_set_style_bg_color(s_read_pill, ui_card_color(), 0);
        lv_obj_set_style_border_color(s_read_pill, ui_border_color(), 0);
        lv_obj_set_style_text_color(s_read_pct_lbl, ui_text_sub_color(), 0);
    }
}

static void refresh_list(bool scroll_to_sel) {
    const lv_color_t accent = ui_accent_color();
    const int n = (int)character_active()->doc_count;
    for (int i = 0; i < n && i < DOC_MAX_ITEMS; i++) {
        if (!s_rows[i]) continue;
        const bool sel = (i == s_sel_idx);
        lv_obj_set_style_bg_color(s_rows[i], sel ? ui_card_sel_color() : ui_card_color(), 0);
        lv_obj_set_style_border_color(s_rows[i], sel ? accent : ui_border_color(), 0);
        if (s_row_nums[i]) {
            lv_obj_set_style_bg_color(s_row_nums[i], sel ? ui_accent_tint_color() : ui_track_color(), 0);
            lv_obj_set_style_text_color(s_row_nums[i], sel ? accent : ui_text_sub_color(), 0);
        }
        if (s_row_titles[i]) {
            lv_obj_set_style_text_color(s_row_titles[i], sel ? ui_text_color() : ui_text_body_color(), 0);
        }
        if (s_row_tags[i]) {
            lv_obj_set_style_text_color(s_row_tags[i], sel ? accent : ui_text_dim_color(), 0);
        }
    }
    if (scroll_to_sel && s_list && s_sel_idx >= 0 && s_sel_idx < n && s_rows[s_sel_idx]) {
        lv_obj_scroll_to_view(s_rows[s_sel_idx], LV_ANIM_ON);
    }
}

static void open_selected_doc(void) {
    const character_pack_t *ch = character_active();
    if (!ch || !ch->docs || s_sel_idx < 0 || s_sel_idx >= (int)ch->doc_count) return;
    const character_doc_t *doc = &ch->docs[s_sel_idx];
    const uint8_t lang = cur_lang_idx();

    if (s_read_title) lv_label_set_text(s_read_title, i18n_str(doc->title_id));
    if (s_read_tag) lv_label_set_text(s_read_tag, i18n_str(doc->tag_id));
    if (s_read_txt) {
        const char *body = doc->body[lang] ? doc->body[lang] : doc->body[0];
        lv_label_set_text(s_read_txt, body ? body : "");
    }
    if (s_read_body) {
        lv_obj_scroll_to_y(s_read_body, 0, LV_ANIM_OFF);
        lv_obj_update_layout(s_read_body);
    }

    s_auto_scroll = false;
    s_scroll_phase = DOC_SCROLL_PAUSE_TOP;
    s_scroll_ticks = 0U;
    s_last_pct = -1;
    refresh_read_badge();
}

static void set_view(doc_view_t v) {
    s_view = v;
    if (s_list_pane) lv_obj_set_hidden(s_list_pane, v != DOC_VIEW_LIST);
    if (s_read_pane) lv_obj_set_hidden(s_read_pane, v != DOC_VIEW_READ);
    if (v == DOC_VIEW_READ) {
        open_selected_doc();
        ui_shell_set_footer_hint(i18n_str(STR_HINT_DOCUMENTS_READ));
    } else {
        s_auto_scroll = false;
        refresh_list(true);
        ui_shell_set_footer_hint(i18n_str(STR_HINT_DOCUMENTS_LIST));
    }
}

static void doc_ui_timer_cb(lv_timer_t *timer) {
    (void)timer;
    if (s_view != DOC_VIEW_READ || !s_read_body) return;

    if (s_auto_scroll) {
        const int32_t cur_y = lv_obj_get_scroll_y(s_read_body);
        const int32_t rem = lv_obj_get_scroll_bottom(s_read_body);
        if (rem <= 0 && cur_y <= 0) {
            s_auto_scroll = false;
            refresh_read_badge();
            return;
        }
        if (s_scroll_phase == DOC_SCROLL_PAUSE_TOP) {
            s_scroll_ticks++;
            if (s_scroll_ticks >= DOC_TOP_PAUSE_TKS) {
                s_scroll_phase = DOC_SCROLL_DOWN;
                s_scroll_ticks = 0U;
            }
        } else if (s_scroll_phase == DOC_SCROLL_DOWN) {
            if (rem > 0) {
                lv_obj_scroll_to_y(s_read_body, cur_y + 1, LV_ANIM_OFF);
            } else {
                s_scroll_phase = DOC_SCROLL_PAUSE_BOT;
                s_scroll_ticks = 0U;
            }
        } else {
            s_scroll_ticks++;
            if (s_scroll_ticks >= DOC_BOT_PAUSE_TKS) {
                lv_obj_scroll_to_y(s_read_body, 0, LV_ANIM_ON);
                s_scroll_phase = DOC_SCROLL_PAUSE_TOP;
                s_scroll_ticks = 0U;
            }
        }
    }
    refresh_read_badge();
}

static void documents_enter(lv_obj_t *viewport) {
    const character_pack_t *ch = character_active();
    const int doc_cnt = (ch && ch->docs) ? (int)ch->doc_count : 0;
    if (s_sel_idx < 0 || s_sel_idx >= doc_cnt) {
        s_sel_idx = 0;
    }
    s_view = DOC_VIEW_LIST;
    s_auto_scroll = false;
    s_scroll_phase = DOC_SCROLL_PAUSE_TOP;
    s_scroll_ticks = 0U;
    s_last_pct = -1;

    /* === Pane 0: Document Index List === */
    s_list_pane = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_list_pane);
    lv_obj_set_size(s_list_pane, UI_SCREEN_W, UI_VIEWPORT_H);
    lv_obj_set_pos(s_list_pane, 0, 0);
    lv_obj_set_scrollable(s_list_pane, false);

    lv_obj_t *banner = ui_create_card(s_list_pane, 208, 28, 10, 0);
    lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_flex_flow(banner, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(banner, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(banner, 7, 0);

    lv_obj_t *b_icon = lv_label_create(banner);
    lv_label_set_text(b_icon, LV_SYMBOL_FILE);
    lv_obj_set_style_text_font(b_icon, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(b_icon, ui_violet_color(), 0);

    lv_obj_t *b_cnt = lv_label_create(banner);
    lv_label_set_text_fmt(b_cnt, i18n_str(STR_DOC_FILES_FMT), doc_cnt);
    lv_obj_set_style_text_font(b_cnt, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(b_cnt, ui_text_color(), 0);

    s_list = lv_obj_create(s_list_pane);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, 208, 214);
    lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, 36);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 6, 0);
    lv_obj_set_style_pad_bottom(s_list, 6, 0);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(s_list, true);

    const int n = doc_cnt;
    for (int i = 0; i < n && i < DOC_MAX_ITEMS; i++) {
        lv_obj_t *row = ui_create_card(s_list, 208, 42, 10, 0);

        lv_obj_t *num = lv_label_create(row);
        lv_label_set_text_fmt(num, "%02d", i + 1);
        lv_obj_set_size(num, 24, 24);
        lv_obj_set_style_radius(num, 6, 0);
        lv_obj_set_style_bg_opa(num, LV_OPA_COVER, 0);
        lv_obj_set_style_text_font(num, &font_sarasa_14, 0);
        lv_obj_set_style_text_align(num, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_top(num, 4, 0);
        lv_obj_align(num, LV_ALIGN_LEFT_MID, 8, 0);

        lv_obj_t *title = lv_label_create(row);
        lv_obj_set_width(title, 158);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        lv_label_set_text(title, i18n_str(ch->docs[i].title_id));
        lv_obj_set_style_text_font(title, &font_sarasa_14, 0);
        lv_obj_set_pos(title, 40, 4);

        lv_obj_t *tag = lv_label_create(row);
        lv_obj_set_width(tag, 158);
        lv_label_set_long_mode(tag, LV_LABEL_LONG_DOT);
        lv_label_set_text(tag, i18n_str(ch->docs[i].tag_id));
        lv_obj_set_style_text_font(tag, &font_sarasa_14, 0);
        lv_obj_set_pos(tag, 40, 21);

        s_rows[i] = row;
        s_row_nums[i] = num;
        s_row_titles[i] = title;
        s_row_tags[i] = tag;
    }

    /* === Pane 1: Document Reader === */
    s_read_pane = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_read_pane);
    lv_obj_set_size(s_read_pane, UI_SCREEN_W, UI_VIEWPORT_H);
    lv_obj_set_pos(s_read_pane, 0, 0);
    lv_obj_set_scrollable(s_read_pane, false);

    lv_obj_t *hdr = ui_create_card(s_read_pane, 208, 42, 10, 6);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 4);

    s_read_title = lv_label_create(hdr);
    lv_obj_set_width(s_read_title, 134);
    lv_label_set_long_mode(s_read_title, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(s_read_title, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_read_title, ui_text_color(), 0);
    lv_obj_set_pos(s_read_title, 4, -1);

    s_read_tag = lv_label_create(hdr);
    lv_obj_set_width(s_read_tag, 134);
    lv_label_set_long_mode(s_read_tag, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(s_read_tag, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_read_tag, ui_violet_color(), 0);
    lv_obj_set_pos(s_read_tag, 4, 15);

    s_read_pill = lv_obj_create(hdr);
    lv_obj_remove_style_all(s_read_pill);
    lv_obj_set_size(s_read_pill, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_radius(s_read_pill, 6, 0);
    lv_obj_set_style_bg_opa(s_read_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_read_pill, 1, 0);
    lv_obj_set_style_pad_hor(s_read_pill, 6, 0);
    lv_obj_align(s_read_pill, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_scrollable(s_read_pill, false);

    s_read_pct_lbl = lv_label_create(s_read_pill);
    lv_obj_set_style_text_font(s_read_pct_lbl, &font_sarasa_14, 0);
    lv_obj_center(s_read_pct_lbl);

    s_read_body = ui_create_card(s_read_pane, 208, 198, 12, 10);
    lv_obj_align(s_read_body, LV_ALIGN_TOP_MID, 0, 52);
    lv_obj_set_scrollbar_mode(s_read_body, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scrollable(s_read_body, true);

    s_read_txt = lv_label_create(s_read_body);
    lv_obj_set_width(s_read_txt, 184);
    lv_label_set_long_mode(s_read_txt, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_read_txt, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_read_txt, ui_text_body_color(), 0);
    lv_obj_set_style_text_line_space(s_read_txt, 3, 0);

    set_view(DOC_VIEW_LIST);
    s_ui_timer = lv_timer_create(doc_ui_timer_cb, 80, NULL);
}

static void documents_exit(void) {
    if (s_ui_timer) {
        lv_timer_delete(s_ui_timer);
        s_ui_timer = NULL;
    }
    s_list_pane = NULL;
    s_list = NULL;
    for (int i = 0; i < DOC_MAX_ITEMS; i++) {
        s_rows[i] = NULL;
        s_row_nums[i] = NULL;
        s_row_titles[i] = NULL;
        s_row_tags[i] = NULL;
    }
    s_read_pane = NULL;
    s_read_title = NULL;
    s_read_tag = NULL;
    s_read_pill = NULL;
    s_read_pct_lbl = NULL;
    s_read_body = NULL;
    s_read_txt = NULL;
}

static void documents_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    const int n = (int)character_active()->doc_count;
    if (n <= 0) return;

    if (s_view == DOC_VIEW_LIST) {
        if (ev != BSP_BTN_CLICK) return;
        if (btn == BSP_BTN_UP) {
            s_sel_idx = (s_sel_idx - 1 + n) % n;
            refresh_list(true);
        } else if (btn == BSP_BTN_DOWN) {
            s_sel_idx = (s_sel_idx + 1) % n;
            refresh_list(true);
        } else if (btn == BSP_BTN_OK) {
            set_view(DOC_VIEW_READ);
        }
        return;
    }

    /* DOC_VIEW_READ */
    if (!s_read_body) return;
    if (btn == BSP_BTN_OK && ev == BSP_BTN_DOUBLE) {
        s_auto_scroll = false;
        lv_obj_scroll_to_y(s_read_body, 0, LV_ANIM_ON);
        s_last_pct = -1;
        refresh_read_badge();
        return;
    }
    if (ev != BSP_BTN_CLICK && ev != BSP_BTN_LONG) return;

    if (btn == BSP_BTN_OK && ev == BSP_BTN_CLICK) {
        s_auto_scroll = !s_auto_scroll;
        s_scroll_phase = DOC_SCROLL_PAUSE_TOP;
        s_scroll_ticks = 0U;
        s_last_pct = -1;
        refresh_read_badge();
        return;
    }

    if ((btn == BSP_BTN_UP || btn == BSP_BTN_DOWN) && ev == BSP_BTN_CLICK) {
        s_auto_scroll = false;
        const int32_t cur_y = lv_obj_get_scroll_y(s_read_body);
        int32_t next_y = (btn == BSP_BTN_UP) ? (cur_y - DOC_SCROLL_STEP_PX)
                                             : (cur_y + DOC_SCROLL_STEP_PX);
        if (next_y < 0) next_y = 0;
        const int32_t max_y = cur_y + lv_obj_get_scroll_bottom(s_read_body);
        if (next_y > max_y) next_y = max_y;
        lv_obj_scroll_to_y(s_read_body, next_y, LV_ANIM_ON);
        s_last_pct = -1;
        refresh_read_badge();
    }
}

static bool documents_on_back(void) {
    if (s_view != DOC_VIEW_LIST) {
        set_view(DOC_VIEW_LIST);
        return true;
    }
    return false;
}

static void documents_preview(char *buf, size_t len) {
    snprintf(buf, len, i18n_str(STR_DOC_FILES_FMT), (int)character_active()->doc_count);
}

const ui_app_desc_t g_app_documents = {
    .id = "documents",
    .title_id = STR_APP_DOCUMENTS,
    .subtitle_id = STR_SUB_DOCUMENTS,
    .icon = LV_SYMBOL_FILE,
    .badge_color = 0x8B5CF6,
    .enter = documents_enter,
    .exit = documents_exit,
    .on_key = documents_on_key,
    .on_tick = NULL,
    .preview = documents_preview,
    .on_back = documents_on_back,
};
