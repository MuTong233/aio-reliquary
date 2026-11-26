#include "ui_app.h"
#include "ui_theme.h"
#include "battery_service.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "esp_app_desc.h"
#include "esp_idf_version.h"
#include "i18n.h"
#include "sys_stats.h"
#include <stdbool.h>
#include <stdio.h>

#define SYS_CARD_COUNT 4

static int s_card_idx = 0;
static int s_mv_min = -1;
static int s_mv_max = -1;
static bool s_anim_running = true;
static bool s_anim_linear = true;

static lv_obj_t *s_scroll;
static lv_obj_t *s_cards[SYS_CARD_COUNT];
static lv_obj_t *s_thumb;

static lv_obj_t *s_fps_lbl;
static lv_obj_t *s_cpu_lbl;
static lv_obj_t *s_mem_lbl;
static lv_obj_t *s_sys_lbl;

static lv_obj_t *s_bat_soc_lbl;
static lv_obj_t *s_bat_mv_lbl;
static lv_obj_t *s_bat_fill;
static lv_obj_t *s_bat_mm_lbl;
static lv_obj_t *s_bat_state_lbl;

static lv_obj_t *s_adc_lbl;
static lv_obj_t *s_adc_fill;
static lv_obj_t *s_last_lbl;
static lv_timer_t *s_adc_timer;

static lv_obj_t *s_anim_lbl;
static lv_obj_t *s_runner;

static const char *btn_name(bsp_btn_t btn) {
    switch (btn) {
    case BSP_BTN_UP:   return "UP";
    case BSP_BTN_DOWN: return "DN";
    case BSP_BTN_OK:   return "OK";
    default:           return "?";
    }
}

static const char *ev_name(bsp_btn_ev_t ev) {
    switch (ev) {
    case BSP_BTN_PRESS:   return "PRS";
    case BSP_BTN_CLICK:   return "CLK";
    case BSP_BTN_DOUBLE:  return "DBL";
    case BSP_BTN_LONG:    return "LNG";
    case BSP_BTN_RELEASE: return "REL";
    default:              return "?";
    }
}

static void anim_x_cb(void *obj, int32_t x) {
    lv_obj_set_x((lv_obj_t *)obj, x);
}

static void anim_y_cb(void *obj, int32_t y) {
    lv_obj_set_y((lv_obj_t *)obj, y);
}

static void sync_runner(void) {
    if (s_anim_lbl) {
        if (!s_anim_running) {
            lv_label_set_text_fmt(s_anim_lbl, "%s · %s",
                                  i18n_str(STR_SYS_BENCH_RUN), i18n_str(STR_SYS_BENCH_PAUSE));
        } else {
            lv_label_set_text_fmt(s_anim_lbl, "%s · %s",
                                  i18n_str(STR_SYS_BENCH_RUN),
                                  s_anim_linear ? i18n_str(STR_SYS_BENCH_LINEAR)
                                                : i18n_str(STR_SYS_BENCH_EASE));
        }
    }
    if (!s_runner) return;
    lv_obj_set_style_bg_color(s_runner, ui_accent_color(), 0);
    lv_anim_delete(s_runner, anim_x_cb);
    if (!s_anim_running) return;

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, s_runner);
    lv_anim_set_values(&a, 0, 178 - 44);
    lv_anim_set_duration(&a, 1100);
    lv_anim_set_playback_duration(&a, 1100);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, s_anim_linear ? lv_anim_path_linear : lv_anim_path_ease_in_out);
    lv_anim_set_exec_cb(&a, anim_x_cb);
    lv_anim_start(&a);
}

static void refresh_stats(void) {
    sys_stats_t stats;
    sys_stats_sample(&stats);
    const uint32_t fps = bsp_lvgl_get_fps();

    if (s_fps_lbl) lv_label_set_text_fmt(s_fps_lbl, "FPS %lu", (unsigned long)fps);
    if (s_cpu_lbl) {
        lv_color_t c = ui_green_color();
        if (stats.cpu_percent >= 80U) c = ui_red_color();
        else if (stats.cpu_percent >= 50U) c = ui_amber_color();
        lv_obj_set_style_text_color(s_cpu_lbl, c, 0);
        lv_label_set_text_fmt(s_cpu_lbl, "CPU %lu%%", (unsigned long)stats.cpu_percent);
    }
    if (s_mem_lbl) {
        lv_label_set_text_fmt(s_mem_lbl, "HEAP %lu KB · DMA %lu KB",
                              (unsigned long)stats.free_heap_kb,
                              (unsigned long)stats.largest_dma_kb);
    }
    if (s_sys_lbl) {
        lv_label_set_text_fmt(s_sys_lbl, "%s %lu · %lus",
                              i18n_str(STR_HOME_TASKS),
                              (unsigned long)stats.task_count,
                              (unsigned long)stats.uptime_sec);
    }

    battery_snapshot_t bat;
    battery_service_get(&bat);
    if (bat.mv >= 0) {
        if (s_mv_min < 0 || bat.mv < s_mv_min) s_mv_min = bat.mv;
        if (s_mv_max < 0 || bat.mv > s_mv_max) s_mv_max = bat.mv;
    }

    lv_color_t bc = ui_text_dim_color();
    int32_t soc = 0;
    if (bat.state == BATTERY_STATE_READY && bat.soc >= 0) {
        soc = bat.soc > 100 ? 100 : bat.soc;
        bc = ui_green_color();
        if (soc <= 15) bc = ui_red_color();
        else if (soc <= 30) bc = ui_amber_color();
    }
    if (s_bat_soc_lbl) {
        lv_obj_set_style_text_color(s_bat_soc_lbl, bc, 0);
        if (bat.state == BATTERY_STATE_READY && bat.soc >= 0) {
            lv_label_set_text_fmt(s_bat_soc_lbl, "BAT %d%%", bat.soc);
        } else {
            lv_label_set_text(s_bat_soc_lbl, "BAT --%");
        }
    }
    if (s_bat_mv_lbl) {
        if (bat.mv >= 0) lv_label_set_text_fmt(s_bat_mv_lbl, "%d mV", bat.mv);
        else lv_label_set_text(s_bat_mv_lbl, "-- mV");
    }
    if (s_bat_fill) {
        lv_obj_set_width(s_bat_fill, (178 * soc) / 100);
        lv_obj_set_style_bg_color(s_bat_fill, bc, 0);
    }
    if (s_bat_mm_lbl) {
        if (s_mv_min >= 0 && s_mv_max >= 0) {
            lv_label_set_text_fmt(s_bat_mm_lbl, "MIN %d · MAX %d mV", s_mv_min, s_mv_max);
        } else {
            lv_label_set_text(s_bat_mm_lbl, "MIN -- · MAX -- mV");
        }
    }
    if (s_bat_state_lbl) {
        if (bat.state == BATTERY_STATE_INIT) {
            lv_label_set_text_fmt(s_bat_state_lbl, "CW2017 %s", i18n_str(STR_HOME_INIT));
        } else if (bat.state == BATTERY_STATE_NOT_FOUND) {
            lv_label_set_text_fmt(s_bat_state_lbl, "CW2017 %s", i18n_str(STR_HOME_NA));
        } else {
            lv_label_set_text_fmt(s_bat_state_lbl, "CW2017 %s · 500mAh", i18n_str(STR_HOME_READY));
        }
    }
}

static void adc_timer_cb(lv_timer_t *t) {
    (void)t;
    const int mv = bsp_button_read_mv();
    if (s_adc_lbl) {
        if (mv >= 0) lv_label_set_text_fmt(s_adc_lbl, "ADC %d mV", mv);
        else lv_label_set_text(s_adc_lbl, "ADC -- mV");
    }
    if (s_adc_fill) {
        int clamped = mv < 0 ? 0 : (mv > 3300 ? 3300 : mv);
        lv_obj_set_width(s_adc_fill, (178 * clamped) / 3300);
    }
}

static void update_card_focus(bool animate) {
    const lv_color_t accent = ui_accent_color();
    for (int i = 0; i < SYS_CARD_COUNT; i++) {
        if (!s_cards[i]) continue;
        lv_obj_set_style_border_color(
            s_cards[i],
            (i == s_card_idx) ? accent : ui_border_color(), 0);
    }
    if (s_scroll) {
        const int32_t y = s_card_idx * 102;
        lv_obj_scroll_to_y(s_scroll, y, animate ? LV_ANIM_ON : LV_ANIM_OFF);
    }
    if (s_thumb) {
        const int32_t target_y = (s_card_idx * (180 - 40)) / (SYS_CARD_COUNT - 1);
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

static void system_enter(lv_obj_t *viewport) {
    s_card_idx = 0;

    s_scroll = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_scroll);
    lv_obj_set_size(s_scroll, 228, UI_VIEWPORT_H);
    lv_obj_set_pos(s_scroll, 0, 0);
    lv_obj_set_flex_flow(s_scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_top(s_scroll, 8, 0);
    lv_obj_set_style_pad_bottom(s_scroll, 14, 0);
    lv_obj_set_style_pad_left(s_scroll, 14, 0);
    lv_obj_set_style_pad_right(s_scroll, 8, 0);
    lv_obj_set_style_pad_row(s_scroll, 10, 0);
    lv_obj_set_scrollbar_mode(s_scroll, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(s_scroll, true);

    lv_obj_t *c0 = ui_create_card(s_scroll, 202, 128, 12, 12);
    s_cards[0] = c0;
    s_fps_lbl = lv_label_create(c0);
    lv_obj_set_style_text_font(s_fps_lbl, &font_sarasa_18, 0);
    lv_obj_set_style_text_color(s_fps_lbl, ui_accent_color(), 0);
    lv_obj_align(s_fps_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    s_cpu_lbl = lv_label_create(c0);
    lv_obj_set_style_text_font(s_cpu_lbl, &font_sarasa_18, 0);
    lv_obj_align(s_cpu_lbl, LV_ALIGN_TOP_RIGHT, 0, 0);

    s_mem_lbl = lv_label_create(c0);
    lv_obj_set_style_text_font(s_mem_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_mem_lbl, ui_text_body_color(), 0);
    lv_obj_align(s_mem_lbl, LV_ALIGN_TOP_LEFT, 0, 32);

    s_sys_lbl = lv_label_create(c0);
    lv_obj_set_style_text_font(s_sys_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_sys_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_sys_lbl, LV_ALIGN_TOP_LEFT, 0, 56);

    const esp_app_desc_t *desc = esp_app_get_description();
    lv_obj_t *ver = lv_label_create(c0);
    lv_label_set_text_fmt(ver, "v%s · LVGL %d.%d.%d",
                          desc ? desc->version : "?",
                          LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
    lv_obj_set_style_text_font(ver, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(ver, ui_text_dim_color(), 0);
    lv_obj_align(ver, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_t *c1 = ui_create_card(s_scroll, 202, 108, 12, 12);
    s_cards[1] = c1;
    s_bat_soc_lbl = lv_label_create(c1);
    lv_obj_set_style_text_font(s_bat_soc_lbl, &font_sarasa_18, 0);
    lv_obj_align(s_bat_soc_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    s_bat_mv_lbl = lv_label_create(c1);
    lv_obj_set_style_text_font(s_bat_mv_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_bat_mv_lbl, ui_text_body_color(), 0);
    lv_obj_align(s_bat_mv_lbl, LV_ALIGN_TOP_RIGHT, 0, 3);

    lv_obj_t *b_track = lv_obj_create(c1);
    lv_obj_remove_style_all(b_track);
    lv_obj_set_size(b_track, 178, 7);
    lv_obj_set_style_radius(b_track, 4, 0);
    lv_obj_set_style_bg_color(b_track, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(b_track, LV_OPA_COVER, 0);
    lv_obj_align(b_track, LV_ALIGN_TOP_LEFT, 0, 30);

    s_bat_fill = lv_obj_create(b_track);
    lv_obj_remove_style_all(s_bat_fill);
    lv_obj_set_size(s_bat_fill, 0, 7);
    lv_obj_set_style_radius(s_bat_fill, 4, 0);
    lv_obj_set_style_bg_opa(s_bat_fill, LV_OPA_COVER, 0);

    s_bat_mm_lbl = lv_label_create(c1);
    lv_obj_set_style_text_font(s_bat_mm_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_bat_mm_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_bat_mm_lbl, LV_ALIGN_TOP_LEFT, 0, 44);

    s_bat_state_lbl = lv_label_create(c1);
    lv_obj_set_style_text_font(s_bat_state_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_bat_state_lbl, ui_text_dim_color(), 0);
    lv_obj_align(s_bat_state_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_t *c2 = ui_create_card(s_scroll, 202, 92, 12, 12);
    s_cards[2] = c2;
    s_adc_lbl = lv_label_create(c2);
    lv_obj_set_style_text_font(s_adc_lbl, &font_sarasa_18, 0);
    lv_obj_set_style_text_color(s_adc_lbl, ui_text_color(), 0);
    lv_obj_align(s_adc_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *a_track = lv_obj_create(c2);
    lv_obj_remove_style_all(a_track);
    lv_obj_set_size(a_track, 178, 6);
    lv_obj_set_style_radius(a_track, 3, 0);
    lv_obj_set_style_bg_color(a_track, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(a_track, LV_OPA_COVER, 0);
    lv_obj_align(a_track, LV_ALIGN_LEFT_MID, 0, 6);

    s_adc_fill = lv_obj_create(a_track);
    lv_obj_remove_style_all(s_adc_fill);
    lv_obj_set_size(s_adc_fill, 0, 6);
    lv_obj_set_style_radius(s_adc_fill, 3, 0);
    lv_obj_set_style_bg_color(s_adc_fill, ui_green_color(), 0);
    lv_obj_set_style_bg_opa(s_adc_fill, LV_OPA_COVER, 0);

    s_last_lbl = lv_label_create(c2);
    lv_label_set_text(s_last_lbl, "KEY  --");
    lv_obj_set_style_text_font(s_last_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_last_lbl, ui_accent_color(), 0);
    lv_obj_align(s_last_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_t *c3 = ui_create_card(s_scroll, 202, 76, 12, 12);
    s_cards[3] = c3;
    s_anim_lbl = lv_label_create(c3);
    lv_obj_set_style_text_font(s_anim_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_anim_lbl, ui_text_body_color(), 0);
    lv_obj_align(s_anim_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *r_track = lv_obj_create(c3);
    lv_obj_remove_style_all(r_track);
    lv_obj_set_size(r_track, 178, 8);
    lv_obj_set_style_radius(r_track, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(r_track, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(r_track, LV_OPA_COVER, 0);
    lv_obj_align(r_track, LV_ALIGN_CENTER, 0, 4);

    s_runner = lv_obj_create(r_track);
    lv_obj_remove_style_all(s_runner);
    lv_obj_set_size(s_runner, 44, 8);
    lv_obj_set_style_radius(s_runner, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_runner, LV_OPA_COVER, 0);

    lv_obj_t *b_hint = lv_label_create(c3);
    lv_label_set_text(b_hint, i18n_str(STR_SYS_BENCH_HINT));
    lv_obj_set_style_text_font(b_hint, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(b_hint, ui_text_dim_color(), 0);
    lv_obj_align(b_hint, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_t *rail = lv_obj_create(viewport);
    lv_obj_remove_style_all(rail);
    lv_obj_set_size(rail, 3, 180);
    lv_obj_set_style_radius(rail, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(rail, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(rail, LV_OPA_COVER, 0);
    lv_obj_align(rail, LV_ALIGN_RIGHT_MID, -5, 0);

    s_thumb = lv_obj_create(rail);
    lv_obj_remove_style_all(s_thumb);
    lv_obj_set_size(s_thumb, 3, 40);
    lv_obj_set_style_radius(s_thumb, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_thumb, LV_OPA_COVER, 0);

    sync_runner();
    refresh_stats();
    adc_timer_cb(NULL);
    s_adc_timer = lv_timer_create(adc_timer_cb, 100, NULL);
    update_card_focus(false);
    ui_shell_set_footer_hint(i18n_str(STR_HINT_SYSTEM));
}

static void system_exit(void) {
    if (s_adc_timer) {
        lv_timer_delete(s_adc_timer);
        s_adc_timer = NULL;
    }
    if (s_runner) {
        lv_anim_delete(s_runner, anim_x_cb);
        s_runner = NULL;
    }
    if (s_thumb) {
        lv_anim_delete(s_thumb, anim_y_cb);
        s_thumb = NULL;
    }
    for (int i = 0; i < SYS_CARD_COUNT; i++) s_cards[i] = NULL;
    s_scroll = NULL;
    s_fps_lbl = NULL;
    s_cpu_lbl = NULL;
    s_mem_lbl = NULL;
    s_sys_lbl = NULL;
    s_bat_soc_lbl = NULL;
    s_bat_mv_lbl = NULL;
    s_bat_fill = NULL;
    s_bat_mm_lbl = NULL;
    s_bat_state_lbl = NULL;
    s_adc_lbl = NULL;
    s_adc_fill = NULL;
    s_last_lbl = NULL;
    s_anim_lbl = NULL;
}

static void system_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (s_last_lbl) {
        lv_label_set_text_fmt(s_last_lbl, "KEY  %s %s", btn_name(btn), ev_name(ev));
    }

    if (btn == BSP_BTN_OK) {
        if (ev == BSP_BTN_CLICK) {
            s_anim_running = !s_anim_running;
            sync_runner();
        } else if (ev == BSP_BTN_DOUBLE) {
            s_anim_linear = !s_anim_linear;
            s_anim_running = true;
            sync_runner();
        }
        return;
    }

    if (ev != BSP_BTN_CLICK) return;
    if (btn == BSP_BTN_UP) {
        s_card_idx = (s_card_idx - 1 + SYS_CARD_COUNT) % SYS_CARD_COUNT;
        update_card_focus(true);
    } else if (btn == BSP_BTN_DOWN) {
        s_card_idx = (s_card_idx + 1) % SYS_CARD_COUNT;
        update_card_focus(true);
    }
}

static void system_on_tick(void) {
    refresh_stats();
}

static void system_preview(char *buf, size_t len) {
    sys_stats_t stats;
    sys_stats_sample(&stats);
    snprintf(buf, len, "CPU %lu%%", (unsigned long)stats.cpu_percent);
}

const ui_app_desc_t g_app_system = {
    .id = "system",
    .title_id = STR_APP_SYSTEM,
    .subtitle_id = STR_SUB_SYSTEM,
    .icon = LV_SYMBOL_DRIVE,
    .badge_color = 0x10B981,
    .enter = system_enter,
    .exit = system_exit,
    .on_key = system_on_key,
    .on_tick = system_on_tick,
    .preview = system_preview,
};
