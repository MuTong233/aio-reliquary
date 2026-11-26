#include "ui_app.h"
#include "ui_theme.h"
#include "esp_timer.h"
#include "i18n.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define MAX_LAPS 4

static bool s_running = false;
static int64_t s_accum_us = 0;
static int64_t s_start_us = 0;
static uint32_t s_laps_ms[MAX_LAPS];
static int s_lap_count = 0;
static int s_lap_scroll = 0;

static lv_obj_t *s_mmss_lbl;
static lv_obj_t *s_tenth_lbl;
static lv_obj_t *s_state_lbl;
static lv_obj_t *s_prog_fill;
static lv_obj_t *s_laps_list;
static lv_obj_t *s_lap_lbls[MAX_LAPS];
static lv_timer_t *s_timer;

static uint32_t s_last_total_s = UINT32_MAX;
static uint32_t s_last_tenths = UINT32_MAX;
static int s_last_state_kind = -1;

static uint32_t get_elapsed_ms(void) {
    int64_t total_us = s_accum_us;
    if (s_running) {
        total_us += (esp_timer_get_time() - s_start_us);
    }
    if (total_us < 0) total_us = 0;
    return (uint32_t)(total_us / 1000LL);
}

static void refresh_display(void) {
    const uint32_t ms = get_elapsed_ms();
    const uint32_t total_s = ms / 1000U;
    const uint32_t mins = (total_s / 60U) % 100U;
    const uint32_t secs = total_s % 60U;
    const uint32_t tenths = (ms % 1000U) / 100U;

    if (total_s != s_last_total_s) {
        s_last_total_s = total_s;
        if (s_mmss_lbl) {
            lv_label_set_text_fmt(s_mmss_lbl, "%02lu:%02lu",
                                  (unsigned long)mins, (unsigned long)secs);
        }
    }
    if (tenths != s_last_tenths) {
        s_last_tenths = tenths;
        if (s_tenth_lbl) {
            lv_label_set_text_fmt(s_tenth_lbl, ".%lu", (unsigned long)tenths);
            lv_obj_set_style_text_color(s_tenth_lbl, ui_accent_color(), 0);
        }
    }
    if (s_prog_fill) {
        const int32_t sec_ms = (int32_t)(ms % 60000U);
        lv_obj_set_width(s_prog_fill, (182 * sec_ms) / 60000);
        lv_obj_set_style_bg_color(s_prog_fill, ui_accent_color(), 0);
    }
    const int state_kind = s_running ? 2 : (ms > 0 ? 1 : 0);
    if (state_kind != s_last_state_kind) {
        s_last_state_kind = state_kind;
        if (s_state_lbl) {
            if (state_kind == 2) {
                lv_label_set_text(s_state_lbl, i18n_str(STR_SW_RUNNING));
                lv_obj_set_style_text_color(s_state_lbl, ui_green_color(), 0);
            } else if (state_kind == 1) {
                lv_label_set_text(s_state_lbl, i18n_str(STR_SW_PAUSED));
                lv_obj_set_style_text_color(s_state_lbl, ui_amber_color(), 0);
            } else {
                lv_label_set_text(s_state_lbl, i18n_str(STR_SW_READY));
                lv_obj_set_style_text_color(s_state_lbl, ui_text_sub_color(), 0);
            }
        }
    }
}

static void refresh_laps(void) {
    if (!s_laps_list) return;
    for (int i = 0; i < MAX_LAPS; i++) {
        if (!s_lap_lbls[i]) continue;
        if (i < s_lap_count) {
            const uint32_t ms = s_laps_ms[s_lap_count - 1 - i];
            const uint32_t total_s = ms / 1000U;
            lv_label_set_text_fmt(s_lap_lbls[i], "%s %d    %02lu:%02lu.%lu",
                                  i18n_str(STR_SW_LAP),
                                  s_lap_count - i,
                                  (unsigned long)((total_s / 60U) % 100U),
                                  (unsigned long)(total_s % 60U),
                                  (unsigned long)((ms % 1000U) / 100U));
            lv_obj_set_style_text_color(
                s_lap_lbls[i],
                (i == 0) ? ui_accent_color() : ui_text_body_color(), 0);
        } else if (i == 0 && s_lap_count == 0) {
            lv_label_set_text(s_lap_lbls[0], i18n_str(STR_SW_NO_LAPS));
            lv_obj_set_style_text_color(s_lap_lbls[0], ui_text_dim_color(), 0);
        } else {
            lv_label_set_text(s_lap_lbls[i], "");
        }
    }
}

static void sw_timer_cb(lv_timer_t *t) {
    (void)t;
    refresh_display();
}

static void stopwatch_enter(lv_obj_t *viewport) {
    s_last_total_s = UINT32_MAX;
    s_last_tenths = UINT32_MAX;
    s_last_state_kind = -1;

    lv_obj_t *hero = ui_create_card(viewport, 206, 114, 14, 10);
    lv_obj_align(hero, LV_ALIGN_TOP_MID, 0, 10);

    lv_obj_t *row = lv_obj_create(hero);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 2);

    s_mmss_lbl = lv_label_create(row);
    lv_obj_set_style_text_font(s_mmss_lbl, &font_sarasa_48, 0);
    lv_obj_set_style_text_color(s_mmss_lbl, ui_text_color(), 0);

    s_tenth_lbl = lv_label_create(row);
    lv_obj_set_style_text_font(s_tenth_lbl, &font_sarasa_28, 0);
    lv_obj_set_style_pad_bottom(s_tenth_lbl, 6, 0);

    s_state_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_state_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_state_lbl, LV_ALIGN_BOTTOM_MID, 0, -12);

    lv_obj_t *track = lv_obj_create(hero);
    lv_obj_remove_style_all(track);
    lv_obj_set_size(track, 182, 5);
    lv_obj_set_style_radius(track, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(track, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_align(track, LV_ALIGN_BOTTOM_MID, 0, 0);

    s_prog_fill = lv_obj_create(track);
    lv_obj_remove_style_all(s_prog_fill);
    lv_obj_set_size(s_prog_fill, 0, 5);
    lv_obj_set_style_radius(s_prog_fill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_prog_fill, LV_OPA_COVER, 0);

    lv_obj_t *laps_card = ui_create_card(viewport, 206, 86, 12, 8);
    lv_obj_align(laps_card, LV_ALIGN_TOP_MID, 0, 132);

    s_laps_list = lv_obj_create(laps_card);
    lv_obj_remove_style_all(s_laps_list);
    lv_obj_set_size(s_laps_list, 186, 68);
    lv_obj_set_flex_flow(s_laps_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_laps_list, 6, 0);
    lv_obj_set_scrollbar_mode(s_laps_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(s_laps_list, true);

    for (int i = 0; i < MAX_LAPS; i++) {
        lv_obj_t *lbl = lv_label_create(s_laps_list);
        lv_obj_set_style_text_font(lbl, &font_sarasa_14, 0);
        s_lap_lbls[i] = lbl;
    }

    refresh_display();
    refresh_laps();
    if (s_running) {
        s_timer = lv_timer_create(sw_timer_cb, 50, NULL);
    }
    ui_shell_set_footer_hint(i18n_str(STR_HINT_STOPWATCH));
}

static void stopwatch_exit(void) {
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_mmss_lbl = NULL;
    s_tenth_lbl = NULL;
    s_state_lbl = NULL;
    s_prog_fill = NULL;
    s_laps_list = NULL;
    for (int i = 0; i < MAX_LAPS; i++) s_lap_lbls[i] = NULL;
}

static void stopwatch_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
        if (s_running) {
            const uint32_t ms = get_elapsed_ms();
            if (s_lap_count < MAX_LAPS) {
                s_laps_ms[s_lap_count++] = ms;
            } else {
                for (int i = 0; i < MAX_LAPS - 1; i++) {
                    s_laps_ms[i] = s_laps_ms[i + 1];
                }
                s_laps_ms[MAX_LAPS - 1] = ms;
            }
            s_lap_scroll = 0;
            if (s_laps_list) lv_obj_scroll_to_y(s_laps_list, 0, LV_ANIM_ON);
            refresh_laps();
        } else {
            s_accum_us = 0;
            s_lap_count = 0;
            s_lap_scroll = 0;
            refresh_display();
            refresh_laps();
        }
        return;
    }

    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_OK) {
        if (s_running) {
            s_accum_us += (esp_timer_get_time() - s_start_us);
            s_running = false;
            if (s_timer) {
                lv_timer_delete(s_timer);
                s_timer = NULL;
            }
        } else {
            s_start_us = esp_timer_get_time();
            s_running = true;
            if (!s_timer) {
                s_timer = lv_timer_create(sw_timer_cb, 50, NULL);
            }
        }
        refresh_display();
    } else if (btn == BSP_BTN_UP && s_laps_list) {
        s_lap_scroll = s_lap_scroll > 0 ? s_lap_scroll - 1 : 0;
        lv_obj_scroll_to_y(s_laps_list, s_lap_scroll * 20, LV_ANIM_ON);
    } else if (btn == BSP_BTN_DOWN && s_laps_list) {
        if (s_lap_scroll + 1 < s_lap_count) s_lap_scroll++;
        lv_obj_scroll_to_y(s_laps_list, s_lap_scroll * 20, LV_ANIM_ON);
    }
}

static void stopwatch_preview(char *buf, size_t len) {
    const uint32_t ms = get_elapsed_ms();
    const uint32_t total_s = ms / 1000U;
    snprintf(buf, len, "%02lu:%02lu.%lu",
             (unsigned long)((total_s / 60U) % 100U),
             (unsigned long)(total_s % 60U),
             (unsigned long)((ms % 1000U) / 100U));
}

const ui_app_desc_t g_app_stopwatch = {
    .id = "stopwatch",
    .title_id = STR_APP_STOPWATCH,
    .subtitle_id = STR_SUB_STOPWATCH,
    .icon = LV_SYMBOL_REFRESH,
    .badge_color = 0x0EA5E9,
    .enter = stopwatch_enter,
    .exit = stopwatch_exit,
    .on_key = stopwatch_on_key,
    .on_tick = NULL,
    .preview = stopwatch_preview,
};
