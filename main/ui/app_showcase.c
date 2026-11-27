#include "ui_app.h"
#include "ui_theme.h"
#include "lvgl_private.h"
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

#define SHOWCASE_STRIP_ROWS 16
#define SHOWCASE_STRIP_BYTES (SHOWCASE_W * SHOWCASE_STRIP_ROWS * sizeof(uint16_t))
#define SHOWCASE_ZOOM_STOPS 4
#define SHOWCASE_HUD_HOLD_TICKS 25U /* ~4.5s at 180ms tick */

typedef enum {
    SC_OVERLAY_HUD = 0,
    SC_OVERLAY_DOSSIER,
    SC_OVERLAY_PURE,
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

static const uint32_t s_showcase_magic = 0x39100450U;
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
static lv_draw_buf_t s_strip_buf;

static uint8_t s_frame = 0U;
static int s_zoom_idx = 2; /* Focus (2.15x) default */
static uint16_t s_zoom_q8 = SHOWCASE_ZOOM_FOCUS_Q8;
static bool s_paused = false;
static sc_overlay_t s_overlay = SC_OVERLAY_HUD;
static uint32_t s_hud_ticks = SHOWCASE_HUD_HOLD_TICKS;

static lv_obj_t *s_img = NULL;
static lv_obj_t *s_hdr_pill = NULL;
static lv_obj_t *s_hdr_title = NULL;
static lv_obj_t *s_hdr_zoom = NULL;
static lv_obj_t *s_bday_pill = NULL;
static lv_obj_t *s_bday_lbl = NULL;
static lv_obj_t *s_dossier_card = NULL;
static lv_obj_t *s_dossier_bday = NULL;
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
    if (h > SHOWCASE_STRIP_ROWS) h = SHOWCASE_STRIP_ROWS;

    showcase_render_strip(s_frame, s_zoom_q8, y, h, s_strip_pixels);
    lv_draw_buf_init(&s_strip_buf, SHOWCASE_W, (uint32_t)h,
                     LV_COLOR_FORMAT_RGB565, SHOWCASE_W * 2U,
                     s_strip_pixels, SHOWCASE_STRIP_BYTES);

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
            lv_label_set_text_fmt(s_hdr_zoom, "%s %lu.%lux",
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
    if (s_dossier_bday) {
        if (is_bday) {
            lv_label_set_text(s_dossier_bday, i18n_str(STR_SC_BDAY_TODAY));
            lv_obj_set_style_text_color(s_dossier_bday, lv_color_hex(0xF5B942), 0);
        } else {
            lv_label_set_text_fmt(s_dossier_bday, i18n_str(STR_SC_BDAY_IN), bday_days);
            lv_obj_set_style_text_color(s_dossier_bday, ui_accent_color(), 0);
        }
    }

    const bool show_hud = (s_overlay == SC_OVERLAY_DOSSIER) ||
                          (s_overlay == SC_OVERLAY_HUD && s_hud_ticks > 0U);
    if (s_hdr_pill) lv_obj_set_hidden(s_hdr_pill, !show_hud);
    if (s_bday_pill) lv_obj_set_hidden(s_bday_pill, !(is_bday && s_overlay != SC_OVERLAY_PURE));
    if (s_dossier_card) lv_obj_set_hidden(s_dossier_card, s_overlay != SC_OVERLAY_DOSSIER);
}

static void sc_timer_cb(lv_timer_t *timer) {
    (void)timer;
    if (!s_paused) {
        s_frame = (uint8_t)((s_frame + 1U) % SHOWCASE_FRAME_COUNT);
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

    lv_anim_delete(&s_zoom_q8, zoom_anim_cb);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &s_zoom_q8);
    lv_anim_set_values(&a, (int32_t)s_zoom_q8, (int32_t)ZOOM_PRESETS[s_zoom_idx]);
    lv_anim_set_duration(&a, 280);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, zoom_anim_cb);
    lv_anim_start(&a);
    refresh_overlays();
}

static void showcase_enter(lv_obj_t *viewport) {
    ensure_decoder_registered();

    uint16_t *strip = malloc(SHOWCASE_STRIP_BYTES);
    if (!strip) {
        ESP_LOGE(TAG, "Failed to allocate %u B strip buffer", (unsigned)SHOWCASE_STRIP_BYTES);
        return;
    }
    s_strip_pixels = strip;
    lv_obj_add_event_cb(viewport, viewport_delete_cb, LV_EVENT_DELETE, strip);

    ui_shell_set_fullscreen(true);

    s_frame = 0U;
    s_zoom_idx = 2; /* Concentrated Focus view by default */
    s_zoom_q8 = ZOOM_PRESETS[s_zoom_idx];
    s_paused = false;
    s_overlay = SC_OVERLAY_HUD;
    s_hud_ticks = SHOWCASE_HUD_HOLD_TICKS;

    s_img = lv_image_create(viewport);
    lv_image_set_src(s_img, &s_showcase_src);
    lv_obj_set_pos(s_img, 0, 0);
    lv_obj_set_size(s_img, SHOWCASE_W, SHOWCASE_H);

    /* Top floating HUD pill (inset safely below 30px rounded corners) */
    const lv_color_t accent = ui_accent_color();
    s_hdr_pill = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_hdr_pill);
    lv_obj_set_size(s_hdr_pill, 198, 28);
    lv_obj_set_style_radius(s_hdr_pill, 14, 0);
    lv_obj_set_style_bg_color(s_hdr_pill, lv_color_hex(0x0B101B), 0);
    lv_obj_set_style_bg_opa(s_hdr_pill, LV_OPA_70, 0);
    lv_obj_set_style_border_width(s_hdr_pill, 1, 0);
    lv_obj_set_style_border_color(s_hdr_pill, accent, 0);
    lv_obj_set_style_pad_hor(s_hdr_pill, 10, 0);
    lv_obj_align(s_hdr_pill, LV_ALIGN_TOP_MID, 0, 12);
    lv_obj_set_scrollable(s_hdr_pill, false);

    s_hdr_title = lv_label_create(s_hdr_pill);
    lv_label_set_text(s_hdr_title, i18n_str(STR_SC_SKIN_NAME));
    lv_obj_set_style_text_font(s_hdr_title, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_hdr_title, lv_color_hex(0xF8FAFC), 0);
    lv_obj_align(s_hdr_title, LV_ALIGN_LEFT_MID, 0, 0);

    s_hdr_zoom = lv_label_create(s_hdr_pill);
    lv_obj_set_style_text_font(s_hdr_zoom, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_hdr_zoom, accent, 0);
    lv_obj_align(s_hdr_zoom, LV_ALIGN_RIGHT_MID, 0, 0);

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
    lv_obj_align(s_bday_pill, LV_ALIGN_TOP_MID, 0, 44);
    lv_obj_set_scrollable(s_bday_pill, false);

    s_bday_lbl = lv_label_create(s_bday_pill);
    lv_obj_set_style_text_font(s_bday_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_bday_lbl, lv_color_hex(0xF5B942), 0);
    lv_obj_center(s_bday_lbl);

    /* PRTS Operator Dossier Card (toggled with OK) */
    s_dossier_card = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_dossier_card);
    lv_obj_set_size(s_dossier_card, 206, 114);
    lv_obj_set_style_radius(s_dossier_card, 14, 0);
    lv_obj_set_style_bg_color(s_dossier_card, lv_color_hex(0x0B101B), 0);
    lv_obj_set_style_bg_opa(s_dossier_card, LV_OPA_80, 0);
    lv_obj_set_style_border_width(s_dossier_card, 1, 0);
    lv_obj_set_style_border_color(s_dossier_card, accent, 0);
    lv_obj_set_style_pad_all(s_dossier_card, 10, 0);
    lv_obj_align(s_dossier_card, LV_ALIGN_BOTTOM_MID, 0, -18);
    lv_obj_set_scrollable(s_dossier_card, false);

    lv_obj_t *d_name = lv_label_create(s_dossier_card);
    lv_label_set_text_fmt(d_name, "%s · 6★", i18n_str(STR_PET_ROSMON));
    lv_obj_set_style_text_font(d_name, &font_sarasa_18, 0);
    lv_obj_set_style_text_color(d_name, lv_color_hex(0xF8FAFC), 0);
    lv_obj_align(d_name, LV_ALIGN_TOP_LEFT, 0, -2);

    lv_obj_t *d_series = lv_label_create(s_dossier_card);
    lv_label_set_text(d_series, i18n_str(STR_SC_SKIN_SERIES));
    lv_obj_set_style_text_font(d_series, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(d_series, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(d_series, LV_ALIGN_TOP_LEFT, 0, 21);

    lv_obj_t *d_prof = lv_label_create(s_dossier_card);
    lv_label_set_text(d_prof, i18n_str(STR_SC_PROFILE));
    lv_obj_set_style_text_font(d_prof, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(d_prof, lv_color_hex(0xCBD5E1), 0);
    lv_obj_align(d_prof, LV_ALIGN_TOP_LEFT, 0, 39);

    s_dossier_bday = lv_label_create(s_dossier_card);
    lv_obj_set_style_text_font(s_dossier_bday, &font_sarasa_14, 0);
    lv_obj_align(s_dossier_bday, LV_ALIGN_TOP_LEFT, 0, 57);

    lv_obj_t *d_quote = lv_label_create(s_dossier_card);
    lv_obj_set_width(d_quote, 184);
    lv_label_set_long_mode(d_quote, LV_LABEL_LONG_WRAP);
    lv_label_set_text(d_quote, i18n_str(STR_SC_QUOTE));
    lv_obj_set_style_text_font(d_quote, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(d_quote, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(d_quote, LV_ALIGN_BOTTOM_LEFT, 0, 2);

    refresh_overlays();
    s_anim_timer = lv_timer_create(sc_timer_cb, SHOWCASE_FRAME_MS, NULL);
}

static void showcase_exit(void) {
    if (s_anim_timer) {
        lv_timer_delete(s_anim_timer);
        s_anim_timer = NULL;
    }
    lv_anim_delete(&s_zoom_q8, zoom_anim_cb);
    ui_shell_set_fullscreen(false);

    s_img = NULL;
    s_hdr_pill = NULL;
    s_hdr_title = NULL;
    s_hdr_zoom = NULL;
    s_bday_pill = NULL;
    s_bday_lbl = NULL;
    s_dossier_card = NULL;
    s_dossier_bday = NULL;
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
    if (s_overlay == SC_OVERLAY_DOSSIER) {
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
