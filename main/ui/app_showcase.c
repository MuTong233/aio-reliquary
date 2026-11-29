#include "ui_app.h"
#include "ui_theme.h"
#include "lvgl_private.h"
#include "character_pack.h"
#include "esp_log.h"
#include "i18n.h"
#include "rtc_clock.h"
#include "showcase_render.h"
#include "showcase_rosmon_data.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static const char *TAG = "app_showcase";

#define SHOWCASE_STRIP_ROWS     24
#define SHOWCASE_STRIP_BYTES    (SHOWCASE_W * SHOWCASE_STRIP_ROWS * sizeof(uint16_t))
#define SHOWCASE_ZOOM_STOPS     4
#define SHOWCASE_HUD_HOLD_TICKS 90U /* ~4.0s at 44ms tick */

typedef enum {
    SC_OVERLAY_HUD = 0,
    SC_OVERLAY_INFO,  /* Dialog 1/2: Operator, Skin & Birthday */
    SC_OVERLAY_QUOTE, /* Dialog 2/2: Quote & Controls */
    SC_OVERLAY_PURE,  /* Clean full-screen artwork */
    SC_OVERLAY_COUNT,
} sc_overlay_t;

static const uint16_t ZOOM_PRESETS[SHOWCASE_ZOOM_STOPS] = {
    SHOWCASE_ZOOM_MIN_Q8,   /* Full 1.00x */
    SHOWCASE_ZOOM_MID_Q8,   /* Mid 1.45x */
    SHOWCASE_ZOOM_FOCUS_Q8, /* Focus 2.15x (default) */
    SHOWCASE_ZOOM_CLOSE_Q8, /* Close 2.70x */
};

static const str_id_t ZOOM_LABELS[SHOWCASE_ZOOM_STOPS] = {
    STR_SC_FULL,
    STR_SC_MID,
    STR_SC_FOCUS,
    STR_SC_CLOSE,
};

static const uint32_t s_showcase_magic = 0x39100460U;
static const lv_image_dsc_t s_showcase_src = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_RAW,
        .flags = 0,
        .w = SHOWCASE_W,
        .h = SHOWCASE_H,
        .stride = SHOWCASE_W * 2U,
    },
    .data_size = sizeof(s_showcase_magic),
    .data = (const uint8_t *)&s_showcase_magic,
};

static bool s_decoder_registered = false;
static uint16_t *s_strip_pixels = NULL;
static int32_t s_strip_rows = 0;
static size_t s_strip_bytes = 0;
static lv_draw_buf_t s_strip_buf;

static uint8_t s_frame = 0U;
static uint8_t s_subframe = 0U;
static int s_zoom_idx = 2; /* Focus (2.15x) default */
static uint16_t s_zoom_q8 = SHOWCASE_ZOOM_FOCUS_Q8;
static bool s_paused = false;
static bool s_zooming = false;
static sc_overlay_t s_overlay = SC_OVERLAY_HUD;
static uint32_t s_hud_ticks = SHOWCASE_HUD_HOLD_TICKS;

static lv_obj_t *s_img = NULL;
static lv_obj_t *s_hdr_pill = NULL;
static lv_obj_t *s_hdr_zoom = NULL;
static lv_obj_t *s_bday_pill = NULL;
static lv_obj_t *s_bday_lbl = NULL;
static lv_obj_t *s_hud_hint_pill = NULL;
static lv_obj_t *s_info_card = NULL;
static lv_obj_t *s_info_bday = NULL;
static lv_obj_t *s_quote_card = NULL;
static lv_timer_t *s_anim_timer = NULL;

static lv_result_t sc_dec_info_cb(lv_image_decoder_t *decoder,
                                  lv_image_decoder_dsc_t *dsc,
                                  lv_image_header_t *header) {
    (void)decoder;
    if (dsc->src_type != LV_IMAGE_SRC_VARIABLE || dsc->src != &s_showcase_src) {
        return LV_RESULT_INVALID;
    }
    header->magic = LV_IMAGE_HEADER_MAGIC;
    header->cf = LV_COLOR_FORMAT_RGB565;
    header->flags = 0;
    header->w = SHOWCASE_W;
    header->h = SHOWCASE_H;
    header->stride = SHOWCASE_W * 2U;
    return LV_RESULT_OK;
}

static lv_result_t sc_dec_open_cb(lv_image_decoder_t *decoder,
                                  lv_image_decoder_dsc_t *dsc) {
    (void)decoder;
    if (dsc->src_type != LV_IMAGE_SRC_VARIABLE || dsc->src != &s_showcase_src || !s_strip_pixels) {
        return LV_RESULT_INVALID;
    }
    dsc->decoded = NULL; /* Force streaming get_area_cb without full-screen RAM allocation */
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_RGB565;
    dsc->header.w = SHOWCASE_W;
    dsc->header.h = SHOWCASE_H;
    dsc->header.stride = SHOWCASE_W * 2U;
    return LV_RESULT_OK;
}

static lv_result_t sc_dec_get_area_cb(lv_image_decoder_t *decoder,
                                      lv_image_decoder_dsc_t *dsc,
                                      const lv_area_t *full_area,
                                      lv_area_t *decoded_area) {
    (void)decoder;
    if (!s_strip_pixels) return LV_RESULT_INVALID;

    int32_t y = (decoded_area->y1 == LV_COORD_MIN) ? full_area->y1 : (decoded_area->y2 + 1);
    if (y > full_area->y2) return LV_RESULT_INVALID;

    int32_t h = full_area->y2 - y + 1;
    if (h > s_strip_rows) h = s_strip_rows;

    const uint8_t next_frame = (uint8_t)((s_frame + 1U) % SHOWCASE_FRAME_COUNT);
    uint8_t blend_q5 = 0U;
    if (!s_zooming && s_subframe > 0U) {
        const uint32_t q = ((uint32_t)s_subframe * 32U + (SHOWCASE_SUBFRAMES / 2U)) / SHOWCASE_SUBFRAMES;
        blend_q5 = (uint8_t)(q > 31U ? 31U : q);
    }
    showcase_render_strip(s_frame, next_frame, blend_q5, s_zoom_q8, !s_zooming, y, h, s_strip_pixels);
    lv_draw_buf_init(&s_strip_buf, SHOWCASE_W, (uint32_t)h,
                     LV_COLOR_FORMAT_RGB565, SHOWCASE_W * 2U,
                     s_strip_pixels, (uint32_t)s_strip_bytes);

    decoded_area->x1 = 0;
    decoded_area->x2 = (int32_t)SHOWCASE_W - 1;
    decoded_area->y1 = y;
    decoded_area->y2 = y + h - 1;
    dsc->decoded = &s_strip_buf;
    return LV_RESULT_OK;
}

static void sc_dec_close_cb(lv_image_decoder_t *decoder, lv_image_decoder_dsc_t *dsc) {
    (void)decoder;
    dsc->decoded = NULL;
}

static void ensure_decoder_registered(void) {
    if (s_decoder_registered) return;
    lv_image_decoder_t *dec = lv_image_decoder_create();
    if (!dec) {
        ESP_LOGE(TAG, "Failed to create LVGL image decoder");
        return;
    }
    lv_image_decoder_set_info_cb(dec, sc_dec_info_cb);
    lv_image_decoder_set_open_cb(dec, sc_dec_open_cb);
    lv_image_decoder_set_get_area_cb(dec, sc_dec_get_area_cb);
    lv_image_decoder_set_close_cb(dec, sc_dec_close_cb);
    s_decoder_registered = true;
}

static void viewport_delete_cb(lv_event_t *e) {
    uint16_t *buf = (uint16_t *)lv_event_get_user_data(e);
    if (buf == s_strip_pixels) {
        s_strip_pixels = NULL;
        s_strip_rows = 0;
        s_strip_bytes = 0;
    }
    free(buf);
}

static void zoom_anim_cb(void *var, int32_t v) {
    (void)var;
    s_zoom_q8 = (uint16_t)v;
    if (s_img) {
        lv_obj_invalidate(s_img);
    }
}

static void zoom_anim_done_cb(lv_anim_t *a) {
    (void)a;
    s_zooming = false;
    if (s_img) {
        lv_obj_invalidate(s_img);
    }
}

static lv_obj_t *create_overlay_card(lv_obj_t *parent, int32_t pad_row, lv_color_t border_col) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, 208, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x0B101B), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_80, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, border_col, 0);
    lv_obj_set_style_pad_all(card, 12, 0);
    lv_obj_set_style_pad_row(card, pad_row, 0);
    lv_obj_set_layout(card, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_align(card, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_scrollable(card, false);
    return card;
}

static lv_obj_t *create_card_header(lv_obj_t *card, const char *title, const lv_font_t *title_font,
                                    lv_color_t title_col, const char *page_str) {
    lv_obj_t *hdr = lv_obj_create(card);
    lv_obj_remove_style_all(hdr);
    lv_obj_set_size(hdr, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_layout(hdr, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(hdr, false);

    lv_obj_t *t = lv_label_create(hdr);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_font(t, title_font, 0);
    lv_obj_set_style_text_color(t, title_col, 0);

    lv_obj_t *p = lv_label_create(hdr);
    lv_label_set_text(p, page_str);
    lv_obj_set_style_text_font(p, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(p, lv_color_hex(0x94A3B8), 0);
    return hdr;
}

static lv_obj_t *create_wrapped_label(lv_obj_t *card, const char *text, lv_color_t color) {
    lv_obj_t *lbl = lv_label_create(card);
    lv_obj_set_width(lbl, 184);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
    if (text) lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(lbl, color, 0);
    return lbl;
}

static void create_divider(lv_obj_t *card) {
    lv_obj_t *div = lv_obj_create(card);
    lv_obj_remove_style_all(div);
    lv_obj_set_size(div, LV_PCT(100), 1);
    lv_obj_set_style_bg_color(div, lv_color_hex(0x24324A), 0);
    lv_obj_set_style_bg_opa(div, LV_OPA_COVER, 0);
}

static void refresh_overlays(void) {
    struct tm t;
    rtc_clock_get(&t);
    const int bday_days = showcase_days_until_birthday(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    const bool is_bday = (bday_days == 0);

    if (s_hdr_zoom) {
        if (s_paused) {
            lv_label_set_text_fmt(s_hdr_zoom, "%s · %s",
                                  i18n_str(ZOOM_LABELS[s_zoom_idx]), i18n_str(STR_SC_PAUSED));
        } else {
            const uint32_t tenths = ((uint32_t)ZOOM_PRESETS[s_zoom_idx] * 10U + 128U) / 256U;
            lv_label_set_text_fmt(s_hdr_zoom, "%s · %lu.%lux",
                                  i18n_str(ZOOM_LABELS[s_zoom_idx]),
                                  (unsigned long)(tenths / 10U),
                                  (unsigned long)(tenths % 10U));
        }
    }

    if (s_bday_lbl) {
        if (is_bday) {
            lv_label_set_text(s_bday_lbl, i18n_str(STR_SC_BDAY_TODAY));
        } else {
            lv_label_set_text_fmt(s_bday_lbl, i18n_str(STR_SC_BDAY_IN), bday_days);
        }
    }
    if (s_info_bday) {
        if (is_bday) {
            lv_label_set_text(s_info_bday, i18n_str(STR_SC_BDAY_TODAY));
            lv_obj_set_style_text_color(s_info_bday, lv_color_hex(0xF5B942), 0);
        } else {
            lv_label_set_text_fmt(s_info_bday, i18n_str(STR_SC_BDAY_IN), bday_days);
            lv_obj_set_style_text_color(s_info_bday, ui_accent_color(), 0);
        }
    }

    const bool hud_active = (s_overlay == SC_OVERLAY_HUD && s_hud_ticks > 0U);
    const bool show_hdr = (s_overlay == SC_OVERLAY_INFO || s_overlay == SC_OVERLAY_QUOTE || hud_active);
    if (s_hdr_pill) lv_obj_set_hidden(s_hdr_pill, !show_hdr);
    if (s_hud_hint_pill) lv_obj_set_hidden(s_hud_hint_pill, !hud_active);
    if (s_bday_pill) lv_obj_set_hidden(s_bday_pill, !(is_bday && s_overlay != SC_OVERLAY_PURE));
    if (s_info_card) lv_obj_set_hidden(s_info_card, s_overlay != SC_OVERLAY_INFO);
    if (s_quote_card) lv_obj_set_hidden(s_quote_card, s_overlay != SC_OVERLAY_QUOTE);
}

static void sc_timer_cb(lv_timer_t *timer) {
    (void)timer;
    if (!s_paused && !s_zooming) {
        s_subframe++;
        if (s_subframe >= SHOWCASE_SUBFRAMES) {
            s_subframe = 0U;
            s_frame = (uint8_t)((s_frame + 1U) % SHOWCASE_FRAME_COUNT);
        }
        if (s_img) lv_obj_invalidate(s_img);
    }
    if (s_overlay == SC_OVERLAY_HUD && s_hud_ticks > 0U) {
        s_hud_ticks--;
        if (s_hud_ticks == 0U) {
            refresh_overlays();
        }
    }
}

static void start_zoom_to(int next_idx) {
    if (next_idx < 0) next_idx = 0;
    if (next_idx >= SHOWCASE_ZOOM_STOPS) next_idx = SHOWCASE_ZOOM_STOPS - 1;
    s_zoom_idx = next_idx;
    if (s_overlay == SC_OVERLAY_HUD) {
        s_hud_ticks = SHOWCASE_HUD_HOLD_TICKS;
    }

    s_zooming = true;
    lv_anim_delete(&s_zoom_q8, zoom_anim_cb);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &s_zoom_q8);
    lv_anim_set_values(&a, (int32_t)s_zoom_q8, (int32_t)ZOOM_PRESETS[s_zoom_idx]);
    lv_anim_set_duration(&a, 340);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_exec_cb(&a, zoom_anim_cb);
    lv_anim_set_completed_cb(&a, zoom_anim_done_cb);
    lv_anim_start(&a);
    refresh_overlays();
}

static void showcase_enter(lv_obj_t *viewport) {
    ensure_decoder_registered();

    static const int32_t CANDIDATE_ROWS[] = { 16, 12, 8, 4 };
    uint16_t *strip = NULL;
    int32_t rows = 0;
    size_t bytes = 0;
    for (size_t i = 0; i < sizeof(CANDIDATE_ROWS) / sizeof(CANDIDATE_ROWS[0]); i++) {
        const size_t try_bytes = (size_t)SHOWCASE_W * (size_t)CANDIDATE_ROWS[i] * sizeof(uint16_t);
        strip = malloc(try_bytes);
        if (strip) {
            rows = CANDIDATE_ROWS[i];
            bytes = try_bytes;
            break;
        }
    }
    if (!strip) {
        ESP_LOGE(TAG, "Failed to allocate Showcase strip buffer");
        lv_obj_t *err_lbl = lv_label_create(viewport);
        lv_label_set_text(err_lbl, "Low RAM");
        lv_obj_set_style_text_font(err_lbl, &font_sarasa_18, 0);
        lv_obj_set_style_text_color(err_lbl, ui_red_color(), 0);
        lv_obj_center(err_lbl);
        return;
    }
    s_strip_pixels = strip;
    s_strip_rows = rows;
    s_strip_bytes = bytes;
    lv_obj_add_event_cb(viewport, viewport_delete_cb, LV_EVENT_DELETE, strip);

    ui_shell_set_fullscreen(true);

    s_frame = 0U;
    s_subframe = 0U;
    s_zoom_idx = 2; /* Concentrated Focus view by default */
    s_zoom_q8 = ZOOM_PRESETS[s_zoom_idx];
    s_paused = false;
    s_zooming = false;
    s_overlay = SC_OVERLAY_HUD;
    s_hud_ticks = SHOWCASE_HUD_HOLD_TICKS;

    s_img = lv_image_create(viewport);
    lv_image_set_src(s_img, &s_showcase_src);
    lv_obj_set_pos(s_img, 0, 0);
    lv_obj_set_size(s_img, SHOWCASE_W, SHOWCASE_H);

    const lv_color_t accent = ui_accent_color();

    /* Top Compact Zoom Pill (inset below 30px rounded top corners) */
    s_hdr_pill = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_hdr_pill);
    lv_obj_set_size(s_hdr_pill, LV_SIZE_CONTENT, 26);
    lv_obj_set_style_radius(s_hdr_pill, 13, 0);
    lv_obj_set_style_bg_color(s_hdr_pill, lv_color_hex(0x0B101B), 0);
    lv_obj_set_style_bg_opa(s_hdr_pill, LV_OPA_70, 0);
    lv_obj_set_style_border_width(s_hdr_pill, 1, 0);
    lv_obj_set_style_border_color(s_hdr_pill, accent, 0);
    lv_obj_set_style_pad_hor(s_hdr_pill, 14, 0);
    lv_obj_align(s_hdr_pill, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_set_scrollable(s_hdr_pill, false);

    s_hdr_zoom = lv_label_create(s_hdr_pill);
    lv_obj_set_style_text_font(s_hdr_zoom, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_hdr_zoom, accent, 0);
    lv_obj_center(s_hdr_zoom);

    /* Gold Birthday Banner (auto-shown on July 6) */
    s_bday_pill = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_bday_pill);
    lv_obj_set_size(s_bday_pill, LV_SIZE_CONTENT, 24);
    lv_obj_set_style_radius(s_bday_pill, 12, 0);
    lv_obj_set_style_bg_color(s_bday_pill, lv_color_hex(0x2A1F0B), 0);
    lv_obj_set_style_bg_opa(s_bday_pill, LV_OPA_80, 0);
    lv_obj_set_style_border_width(s_bday_pill, 1, 0);
    lv_obj_set_style_border_color(s_bday_pill, lv_color_hex(0xF5B942), 0);
    lv_obj_set_style_pad_hor(s_bday_pill, 10, 0);
    lv_obj_align(s_bday_pill, LV_ALIGN_TOP_MID, 0, 46);
    lv_obj_set_scrollable(s_bday_pill, false);

    s_bday_lbl = lv_label_create(s_bday_pill);
    lv_obj_set_style_text_font(s_bday_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_bday_lbl, lv_color_hex(0xF5B942), 0);
    lv_obj_center(s_bday_lbl);

    /* Bottom Compact HUD Hint Pill */
    s_hud_hint_pill = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_hud_hint_pill);
    lv_obj_set_size(s_hud_hint_pill, LV_SIZE_CONTENT, 22);
    lv_obj_set_style_radius(s_hud_hint_pill, 11, 0);
    lv_obj_set_style_bg_color(s_hud_hint_pill, lv_color_hex(0x0B101B), 0);
    lv_obj_set_style_bg_opa(s_hud_hint_pill, LV_OPA_60, 0);
    lv_obj_set_style_border_width(s_hud_hint_pill, 1, 0);
    lv_obj_set_style_border_color(s_hud_hint_pill, lv_color_hex(0x24324A), 0);
    lv_obj_set_style_pad_hor(s_hud_hint_pill, 12, 0);
    lv_obj_align(s_hud_hint_pill, LV_ALIGN_BOTTOM_MID, 0, -18);
    lv_obj_set_scrollable(s_hud_hint_pill, false);

    lv_obj_t *hud_hint_lbl = lv_label_create(s_hud_hint_pill);
    lv_label_set_text(hud_hint_lbl, i18n_str(STR_SC_HUD_HINT));
    lv_obj_set_style_text_font(hud_hint_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(hud_hint_lbl, lv_color_hex(0xCBD5E1), 0);
    lv_obj_center(hud_hint_lbl);

    /* Dialog 1/2: Operator, Skin & Birthday */
    const character_pack_t *ch = character_active();
    s_info_card = create_overlay_card(viewport, 5, accent);
    char op_title[48];
    snprintf(op_title, sizeof(op_title), "%s · 6★", i18n_str(ch->name_id));
    create_card_header(s_info_card, op_title, &font_sarasa_18, lv_color_hex(0xF8FAFC), "1/2");
    create_wrapped_label(s_info_card, i18n_str(ch->skin_name_id), accent);
    create_wrapped_label(s_info_card, i18n_str(ch->skin_series_id), lv_color_hex(0x94A3B8));
    create_wrapped_label(s_info_card, i18n_str(ch->profile_id), lv_color_hex(0xCBD5E1));
    create_divider(s_info_card);
    s_info_bday = create_wrapped_label(s_info_card, NULL, accent);

    /* Dialog 2/2: Quote & Controls */
    s_quote_card = create_overlay_card(viewport, 6, accent);
    create_card_header(s_quote_card, i18n_str(ch->skin_name_id), &font_sarasa_14, accent, "2/2");
    create_wrapped_label(s_quote_card, i18n_str(ch->quote_id), lv_color_hex(0xF8FAFC));
    create_divider(s_quote_card);
    create_wrapped_label(s_quote_card, i18n_str(STR_HINT_SHOWCASE), lv_color_hex(0x94A3B8));

    refresh_overlays();
    s_anim_timer = lv_timer_create(sc_timer_cb, SHOWCASE_TICK_MS, NULL);
}

static void showcase_exit(void) {
    if (s_anim_timer) {
        lv_timer_delete(s_anim_timer);
        s_anim_timer = NULL;
    }
    lv_anim_delete(&s_zoom_q8, zoom_anim_cb);
    s_zooming = false;
    ui_shell_set_fullscreen(false);

    s_img = NULL;
    s_hdr_pill = NULL;
    s_hdr_zoom = NULL;
    s_bday_pill = NULL;
    s_bday_lbl = NULL;
    s_hud_hint_pill = NULL;
    s_info_card = NULL;
    s_info_bday = NULL;
    s_quote_card = NULL;
}

static void showcase_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
        s_paused = !s_paused;
        if (s_overlay == SC_OVERLAY_HUD) {
            s_hud_ticks = SHOWCASE_HUD_HOLD_TICKS;
        }
        refresh_overlays();
        return;
    }
    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP) {
        start_zoom_to(s_zoom_idx + 1);
    } else if (btn == BSP_BTN_DOWN) {
        start_zoom_to(s_zoom_idx - 1);
    } else if (btn == BSP_BTN_OK) {
        s_overlay = (sc_overlay_t)((s_overlay + 1) % SC_OVERLAY_COUNT);
        if (s_overlay == SC_OVERLAY_HUD) {
            s_hud_ticks = SHOWCASE_HUD_HOLD_TICKS;
        }
        refresh_overlays();
    }
}

static bool showcase_on_back(void) {
    if (s_overlay == SC_OVERLAY_INFO || s_overlay == SC_OVERLAY_QUOTE) {
        s_overlay = SC_OVERLAY_HUD;
        s_hud_ticks = SHOWCASE_HUD_HOLD_TICKS;
        refresh_overlays();
        return true;
    }
    return false;
}

static void showcase_preview(char *buf, size_t len) {
    snprintf(buf, len, "%s", i18n_str(STR_PET_ROSMON));
}

const ui_app_desc_t g_app_showcase = {
    .id = "showcase",
    .title_id = STR_APP_SHOWCASE,
    .subtitle_id = STR_SUB_SHOWCASE,
    .icon = LV_SYMBOL_VIDEO,
    .badge_color = 0xA855F7,
    .enter = showcase_enter,
    .exit = showcase_exit,
    .on_key = showcase_on_key,
    .on_tick = NULL,
    .preview = showcase_preview,
    .on_back = showcase_on_back,
};
