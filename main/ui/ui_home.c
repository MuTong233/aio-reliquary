#include "ui_app.h"
#include "ui_theme.h"
#include "app_settings.h"
#include "battery_service.h"
#include "bsp_display.h"
#include "esp_heap_caps.h"
#include "rtc_clock.h"
#include "sys_stats.h"
#include <stdio.h>
#include <time.h>

#define HOME_PAGE_COUNT 4

static int s_page = 0;

static lv_obj_t *s_pager;
static lv_obj_t *s_dots[HOME_PAGE_COUNT];

// Page 0: Hero Clockface
static lv_obj_t *s_hour_lbl;
static lv_obj_t *s_colon_lbl;
static lv_obj_t *s_min_lbl;
static lv_obj_t *s_sec_lbl;
static lv_obj_t *s_date_lbl;
static lv_obj_t *s_sec_fill;
static lv_obj_t *s_glance_lbl;
static lv_obj_t *s_apps_cue_lbl;

// Page 1: Desk Calendar Widget
static lv_obj_t *s_cal_day_num;
static lv_obj_t *s_cal_wday_lbl;
static lv_obj_t *s_cal_mon_lbl;
static lv_obj_t *s_cal_week_pills[7];
static lv_obj_t *s_cal_week_nums[7];
static lv_obj_t *s_cal_prog_lbl;
static lv_obj_t *s_cal_prog_fill;

// Page 2: System Vitals Widget
static lv_obj_t *s_cpu_arc;
static lv_obj_t *s_cpu_val_lbl;
static lv_obj_t *s_heap_arc;
static lv_obj_t *s_heap_val_lbl;
static lv_obj_t *s_vitals_fps_lbl;
static lv_obj_t *s_vitals_dma_lbl;
static lv_obj_t *s_vitals_up_lbl;

// Page 3: Power & Audio Glance Widget
static lv_obj_t *s_bat_arc;
static lv_obj_t *s_bat_big_lbl;
static lv_obj_t *s_bat_mv_lbl;
static lv_obj_t *s_bat_chip_lbl;
static lv_obj_t *s_bat_mm_lbl;
static lv_obj_t *s_aud_state_lbl;
static lv_obj_t *s_aud_vol_lbl;

static int s_mv_min = -1;
static int s_mv_max = -1;

static void anim_h_cb(void *obj, int32_t h) {
    lv_obj_set_height((lv_obj_t *)obj, h);
}

static void anim_w_cb(void *obj, int32_t w) {
    lv_obj_set_width((lv_obj_t *)obj, w);
}

static void update_page_dots(bool animate) {
    const lv_color_t accent = ui_accent_color();
    const lv_color_t dim = lv_color_hex(UI_BORDER);

    for (int i = 0; i < HOME_PAGE_COUNT; i++) {
        if (!s_dots[i]) continue;
        const bool active = (i == s_page);
        const int32_t target_h = active ? 18 : 6;
        lv_obj_set_style_bg_color(s_dots[i], active ? accent : dim, 0);
        lv_anim_delete(s_dots[i], anim_h_cb);
        if (animate) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, s_dots[i]);
            lv_anim_set_values(&a, lv_obj_get_height(s_dots[i]), target_h);
            lv_anim_set_duration(&a, 160);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
            lv_anim_set_exec_cb(&a, anim_h_cb);
            lv_anim_start(&a);
        } else {
            lv_obj_set_height(s_dots[i], target_h);
        }
    }
}

static void refresh_page0_clock(const struct tm *t, const battery_snapshot_t *bat) {
    static const char *wdays[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    static const char *mons[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                   "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    if (s_hour_lbl) lv_label_set_text_fmt(s_hour_lbl, "%02d", t->tm_hour);
    if (s_min_lbl) lv_label_set_text_fmt(s_min_lbl, "%02d", t->tm_min);
    if (s_colon_lbl) {
        lv_obj_set_style_text_color(
            s_colon_lbl,
            (t->tm_sec & 1) ? lv_color_hex(UI_TEXT_DIM) : lv_color_hex(UI_TEXT), 0);
    }
    if (s_sec_lbl) {
        lv_label_set_text_fmt(s_sec_lbl, ":%02d", t->tm_sec);
        lv_obj_set_style_text_color(s_sec_lbl, ui_accent_color(), 0);
    }
    if (s_date_lbl) {
        const int w = (t->tm_wday >= 0 && t->tm_wday < 7) ? t->tm_wday : 0;
        const int m = (t->tm_mon >= 0 && t->tm_mon < 12) ? t->tm_mon : 0;
        lv_label_set_text_fmt(s_date_lbl, "%s · %s %02d · %04d",
                              wdays[w], mons[m], t->tm_mday, t->tm_year + 1900);
    }
    if (s_sec_fill) {
        const int32_t target_w = ((int32_t)(t->tm_sec + 1) * 184) / 60;
        lv_obj_set_style_bg_color(s_sec_fill, ui_accent_color(), 0);
        lv_anim_delete(s_sec_fill, anim_w_cb);
        if (t->tm_sec == 0) {
            lv_obj_set_width(s_sec_fill, target_w);
        } else {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, s_sec_fill);
            lv_anim_set_values(&a, lv_obj_get_width(s_sec_fill), target_w);
            lv_anim_set_duration(&a, 240);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
            lv_anim_set_exec_cb(&a, anim_w_cb);
            lv_anim_start(&a);
        }
    }
    if (s_glance_lbl) {
        const app_settings_t *cfg = app_settings_get();
        if (bat->state == BATTERY_STATE_READY && bat->soc >= 0) {
            lv_label_set_text_fmt(s_glance_lbl, "BAT %d%% · BL %u%% · VOL %u%%",
                                  bat->soc, (unsigned)cfg->backlight_pct,
                                  (unsigned)cfg->volume_pct);
        } else {
            lv_label_set_text_fmt(s_glance_lbl, "BL %u%% · VOL %u%%",
                                  (unsigned)cfg->backlight_pct,
                                  (unsigned)cfg->volume_pct);
        }
    }
    if (s_apps_cue_lbl) {
        lv_obj_set_style_text_color(s_apps_cue_lbl, ui_accent_color(), 0);
    }
}

static void refresh_page1_calendar(const struct tm *t) {
    static const char *wdays_full[7] = {
        "SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"
    };
    static const char *mons_full[12] = {
        "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
        "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"
    };

    const int year = t->tm_year + 1900;
    const int mon = t->tm_mon + 1;
    const int days_in_mon = rtc_days_in_month(year, mon);

    if (s_cal_day_num) {
        lv_label_set_text_fmt(s_cal_day_num, "%02d", t->tm_mday);
    }
    if (s_cal_wday_lbl) {
        const int w = (t->tm_wday >= 0 && t->tm_wday < 7) ? t->tm_wday : 0;
        lv_label_set_text(s_cal_wday_lbl, wdays_full[w]);
        lv_obj_set_style_text_color(s_cal_wday_lbl, ui_accent_color(), 0);
    }
    if (s_cal_mon_lbl) {
        const int m = (t->tm_mon >= 0 && t->tm_mon < 12) ? t->tm_mon : 0;
        lv_label_set_text_fmt(s_cal_mon_lbl, "%s %04d", mons_full[m], year);
    }

    const lv_color_t accent = ui_accent_color();
    const lv_color_t tint = ui_accent_tint_color();
    for (int i = 0; i < 7; i++) {
        struct tm dt = *t;
        dt.tm_mday += (i - t->tm_wday);
        dt.tm_isdst = -1;
        mktime(&dt);

        const bool is_today = (i == t->tm_wday);
        if (s_cal_week_nums[i]) {
            lv_label_set_text_fmt(s_cal_week_nums[i], "%d", dt.tm_mday);
            lv_obj_set_style_text_color(
                s_cal_week_nums[i],
                is_today ? accent : lv_color_hex(UI_TEXT_BODY), 0);
        }
        if (s_cal_week_pills[i]) {
            lv_obj_set_style_bg_color(s_cal_week_pills[i], is_today ? tint : lv_color_hex(UI_CARD), 0);
            lv_obj_set_style_bg_opa(s_cal_week_pills[i], is_today ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(s_cal_week_pills[i], is_today ? 1 : 0, 0);
            lv_obj_set_style_border_color(s_cal_week_pills[i], accent, 0);
        }
    }

    const int pct = (t->tm_mday * 100) / days_in_mon;
    if (s_cal_prog_lbl) {
        lv_label_set_text_fmt(s_cal_prog_lbl, "MONTH DAY %d/%d · %d%%",
                              t->tm_mday, days_in_mon, pct);
    }
    if (s_cal_prog_fill) {
        lv_obj_set_width(s_cal_prog_fill, (184 * pct) / 100);
        lv_obj_set_style_bg_color(s_cal_prog_fill, accent, 0);
    }
}

static void refresh_page2_vitals(void) {
    sys_stats_t st;
    sys_stats_sample(&st);
    const uint32_t fps = bsp_lvgl_get_fps();

    lv_color_t cpu_col = lv_color_hex(UI_GREEN);
    if (st.cpu_percent >= 80U) cpu_col = lv_color_hex(UI_RED);
    else if (st.cpu_percent >= 50U) cpu_col = lv_color_hex(UI_AMBER);

    if (s_cpu_arc) {
        lv_arc_set_value(s_cpu_arc, (int32_t)st.cpu_percent);
        lv_obj_set_style_arc_color(s_cpu_arc, cpu_col, LV_PART_INDICATOR);
    }
    if (s_cpu_val_lbl) {
        lv_label_set_text_fmt(s_cpu_val_lbl, "%lu%%", (unsigned long)st.cpu_percent);
        lv_obj_set_style_text_color(s_cpu_val_lbl, cpu_col, 0);
    }

    const uint32_t total_kb = (uint32_t)(heap_caps_get_total_size(MALLOC_CAP_8BIT) / 1024U);
    uint32_t used_pct = 0;
    if (total_kb > 0 && st.free_heap_kb <= total_kb) {
        used_pct = ((total_kb - st.free_heap_kb) * 100U) / total_kb;
    }
    if (s_heap_arc) {
        lv_arc_set_value(s_heap_arc, (int32_t)used_pct);
        lv_obj_set_style_arc_color(s_heap_arc, ui_accent_color(), LV_PART_INDICATOR);
    }
    if (s_heap_val_lbl) {
        lv_label_set_text_fmt(s_heap_val_lbl, "%luK", (unsigned long)st.free_heap_kb);
        lv_obj_set_style_text_color(s_heap_val_lbl, ui_accent_color(), 0);
    }

    if (s_vitals_fps_lbl) {
        lv_label_set_text_fmt(s_vitals_fps_lbl, "FPS %lu · TASKS %lu",
                              (unsigned long)fps, (unsigned long)st.task_count);
    }
    if (s_vitals_dma_lbl) {
        lv_label_set_text_fmt(s_vitals_dma_lbl, "DMA MAX %lu KB · FREE %lu KB",
                              (unsigned long)st.largest_dma_kb,
                              (unsigned long)st.free_heap_kb);
    }
    if (s_vitals_up_lbl) {
        const uint32_t h = st.uptime_sec / 3600U;
        const uint32_t m = (st.uptime_sec % 3600U) / 60U;
        const uint32_t s = st.uptime_sec % 60U;
        lv_label_set_text_fmt(s_vitals_up_lbl, "UPTIME  %02lu:%02lu:%02lu",
                              (unsigned long)h, (unsigned long)m, (unsigned long)s);
    }
}

static void refresh_page3_power_audio(const battery_snapshot_t *bat) {
    if (bat->mv >= 0) {
        if (s_mv_min < 0 || bat->mv < s_mv_min) s_mv_min = bat->mv;
        if (s_mv_max < 0 || bat->mv > s_mv_max) s_mv_max = bat->mv;
    }

    lv_color_t col = lv_color_hex(UI_TEXT_DIM);
    int32_t soc = 0;
    if (bat->state == BATTERY_STATE_READY && bat->soc >= 0) {
        soc = bat->soc > 100 ? 100 : bat->soc;
        col = lv_color_hex(UI_GREEN);
        if (soc <= 15) col = lv_color_hex(UI_RED);
        else if (soc <= 30) col = lv_color_hex(UI_AMBER);
    }

    if (s_bat_arc) {
        lv_arc_set_value(s_bat_arc, soc);
        lv_obj_set_style_arc_color(s_bat_arc, col, LV_PART_INDICATOR);
    }
    if (s_bat_big_lbl) {
        lv_obj_set_style_text_color(s_bat_big_lbl, col, 0);
        if (bat->state == BATTERY_STATE_READY && bat->soc >= 0) {
            lv_label_set_text_fmt(s_bat_big_lbl, "%d%%", bat->soc);
        } else {
            lv_label_set_text(s_bat_big_lbl, "--%");
        }
    }
    if (s_bat_mv_lbl) {
        if (bat->mv >= 0) lv_label_set_text_fmt(s_bat_mv_lbl, "%d mV", bat->mv);
        else lv_label_set_text(s_bat_mv_lbl, "-- mV");
    }
    if (s_bat_chip_lbl) {
        if (bat->state == BATTERY_STATE_INIT) lv_label_set_text(s_bat_chip_lbl, "CW2017 INIT");
        else if (bat->state == BATTERY_STATE_NOT_FOUND) lv_label_set_text(s_bat_chip_lbl, "CW2017 N/A");
        else lv_label_set_text(s_bat_chip_lbl, "CW2017 OK");
    }
    if (s_bat_mm_lbl) {
        if (s_mv_min >= 0 && s_mv_max >= 0) {
            lv_label_set_text_fmt(s_bat_mm_lbl, "%d-%d", s_mv_min, s_mv_max);
        } else {
            lv_label_set_text(s_bat_mm_lbl, "-- / --");
        }
    }
    if (s_aud_state_lbl) {
        lv_label_set_text(s_aud_state_lbl, ui_is_audio_ready() ? "ES8311 OK" : "ES8311 N/A");
        lv_obj_set_style_text_color(
            s_aud_state_lbl,
            ui_is_audio_ready() ? ui_accent_color() : lv_color_hex(UI_RED), 0);
    }
    if (s_aud_vol_lbl) {
        lv_label_set_text_fmt(s_aud_vol_lbl, "VOL %u%%",
                              (unsigned)app_settings_get()->volume_pct);
    }
}

static void refresh_all_pages(void) {
    struct tm t;
    rtc_clock_get(&t);
    battery_snapshot_t bat;
    battery_service_get(&bat);

    refresh_page0_clock(&t, &bat);
    refresh_page1_calendar(&t);
    refresh_page2_vitals();
    refresh_page3_power_audio(&bat);
}

static lv_obj_t *make_subpage(lv_obj_t *pager) {
    lv_obj_t *p = lv_obj_create(pager);
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, UI_SCREEN_W, UI_VIEWPORT_H);
    lv_obj_set_scrollable(p, false);
    return p;
}

static lv_obj_t *make_gauge(lv_obj_t *parent, int32_t size, lv_obj_t **val_lbl, const char *cap) {
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_size(arc, size, size);
    lv_arc_set_rotation(arc, 135);
    lv_arc_set_bg_angles(arc, 0, 270);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 0);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_set_clickable(arc, false);
    lv_obj_set_style_arc_width(arc, 8, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 8, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(UI_TRACK), LV_PART_MAIN);

    *val_lbl = lv_label_create(arc);
    lv_obj_set_style_text_font(*val_lbl, &font_harmony_18, 0);
    lv_obj_align(*val_lbl, LV_ALIGN_CENTER, 0, -4);

    lv_obj_t *cap_lbl = lv_label_create(arc);
    lv_label_set_text(cap_lbl, cap);
    lv_obj_set_style_text_font(cap_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(cap_lbl, lv_color_hex(UI_TEXT_DIM), 0);
    lv_obj_align(cap_lbl, LV_ALIGN_BOTTOM_MID, 0, -4);

    return arc;
}

static void build_page0(lv_obj_t *p) {
    lv_obj_t *row = lv_obj_create(p);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 20);

    s_hour_lbl = lv_label_create(row);
    lv_obj_set_style_text_font(s_hour_lbl, &font_harmony_48, 0);
    lv_obj_set_style_text_color(s_hour_lbl, lv_color_hex(UI_TEXT), 0);

    s_colon_lbl = lv_label_create(row);
    lv_label_set_text(s_colon_lbl, ":");
    lv_obj_set_style_text_font(s_colon_lbl, &font_harmony_48, 0);
    lv_obj_set_style_text_color(s_colon_lbl, lv_color_hex(UI_TEXT), 0);

    s_min_lbl = lv_label_create(row);
    lv_obj_set_style_text_font(s_min_lbl, &font_harmony_48, 0);
    lv_obj_set_style_text_color(s_min_lbl, lv_color_hex(UI_TEXT), 0);

    s_sec_lbl = lv_label_create(p);
    lv_obj_set_style_text_font(s_sec_lbl, &font_harmony_18, 0);
    lv_obj_align(s_sec_lbl, LV_ALIGN_TOP_MID, 0, 78);

    lv_obj_t *date_pill = ui_create_card(p, 184, 28, 14, 0);
    lv_obj_align(date_pill, LV_ALIGN_TOP_MID, 0, 108);
    s_date_lbl = lv_label_create(date_pill);
    lv_obj_set_style_text_font(s_date_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(s_date_lbl, lv_color_hex(UI_TEXT_BODY), 0);
    lv_obj_center(s_date_lbl);

    lv_obj_t *sec_track = lv_obj_create(p);
    lv_obj_remove_style_all(sec_track);
    lv_obj_set_size(sec_track, 184, 5);
    lv_obj_set_style_radius(sec_track, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(sec_track, lv_color_hex(UI_TRACK), 0);
    lv_obj_set_style_bg_opa(sec_track, LV_OPA_COVER, 0);
    lv_obj_align(sec_track, LV_ALIGN_TOP_MID, 0, 150);

    s_sec_fill = lv_obj_create(sec_track);
    lv_obj_remove_style_all(s_sec_fill);
    lv_obj_set_size(s_sec_fill, 0, 5);
    lv_obj_set_style_radius(s_sec_fill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_sec_fill, LV_OPA_COVER, 0);

    lv_obj_t *glance = ui_create_card(p, 206, 56, 12, 10);
    lv_obj_align(glance, LV_ALIGN_TOP_MID, 0, 170);

    s_glance_lbl = lv_label_create(glance);
    lv_obj_set_style_text_font(s_glance_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(s_glance_lbl, lv_color_hex(UI_TEXT_SUB), 0);
    lv_obj_align(s_glance_lbl, LV_ALIGN_TOP_LEFT, 2, 0);

    s_apps_cue_lbl = lv_label_create(glance);
    lv_label_set_text(s_apps_cue_lbl, "OK  Open App Menu →");
    lv_obj_set_style_text_font(s_apps_cue_lbl, &font_harmony_14, 0);
    lv_obj_align(s_apps_cue_lbl, LV_ALIGN_BOTTOM_LEFT, 2, 0);
}

static void build_page1(lv_obj_t *p) {
    static const char *wchars[7] = {"S", "M", "T", "W", "T", "F", "S"};

    lv_obj_t *hero = ui_create_card(p, 206, 92, 14, 12);
    lv_obj_align(hero, LV_ALIGN_TOP_MID, 0, 12);

    s_cal_day_num = lv_label_create(hero);
    lv_obj_set_style_text_font(s_cal_day_num, &font_harmony_48, 0);
    lv_obj_set_style_text_color(s_cal_day_num, lv_color_hex(UI_TEXT), 0);
    lv_obj_align(s_cal_day_num, LV_ALIGN_LEFT_MID, 2, 0);

    s_cal_wday_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_cal_wday_lbl, &font_harmony_18, 0);
    lv_obj_align(s_cal_wday_lbl, LV_ALIGN_TOP_RIGHT, -2, 10);

    s_cal_mon_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_cal_mon_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(s_cal_mon_lbl, lv_color_hex(UI_TEXT_BODY), 0);
    lv_obj_align(s_cal_mon_lbl, LV_ALIGN_BOTTOM_RIGHT, -2, -10);

    lv_obj_t *week_card = ui_create_card(p, 206, 68, 12, 8);
    lv_obj_align(week_card, LV_ALIGN_TOP_MID, 0, 114);

    for (int i = 0; i < 7; i++) {
        const int32_t col_x = 4 + i * 27;
        lv_obj_t *hdr = lv_label_create(week_card);
        lv_label_set_text(hdr, wchars[i]);
        lv_obj_set_style_text_font(hdr, &font_harmony_14, 0);
        lv_obj_set_style_text_color(hdr, lv_color_hex(UI_TEXT_DIM), 0);
        lv_obj_set_pos(hdr, col_x + 7, 0);

        lv_obj_t *pill = lv_obj_create(week_card);
        lv_obj_remove_style_all(pill);
        lv_obj_set_size(pill, 24, 24);
        lv_obj_set_style_radius(pill, 7, 0);
        lv_obj_set_pos(pill, col_x, 22);
        s_cal_week_pills[i] = pill;

        lv_obj_t *num = lv_label_create(pill);
        lv_obj_set_style_text_font(num, &font_harmony_14, 0);
        lv_obj_center(num);
        s_cal_week_nums[i] = num;
    }

    lv_obj_t *prog_card = ui_create_card(p, 206, 42, 10, 10);
    lv_obj_align(prog_card, LV_ALIGN_TOP_MID, 0, 192);

    s_cal_prog_lbl = lv_label_create(prog_card);
    lv_obj_set_style_text_font(s_cal_prog_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(s_cal_prog_lbl, lv_color_hex(UI_TEXT_SUB), 0);
    lv_obj_align(s_cal_prog_lbl, LV_ALIGN_TOP_LEFT, 0, -2);

    lv_obj_t *track = lv_obj_create(prog_card);
    lv_obj_remove_style_all(track);
    lv_obj_set_size(track, 184, 5);
    lv_obj_set_style_radius(track, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(track, lv_color_hex(UI_TRACK), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_align(track, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    s_cal_prog_fill = lv_obj_create(track);
    lv_obj_remove_style_all(s_cal_prog_fill);
    lv_obj_set_size(s_cal_prog_fill, 0, 5);
    lv_obj_set_style_radius(s_cal_prog_fill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_cal_prog_fill, LV_OPA_COVER, 0);
}

static void build_page2(lv_obj_t *p) {
    lv_obj_t *g_card = ui_create_card(p, 206, 114, 14, 10);
    lv_obj_align(g_card, LV_ALIGN_TOP_MID, 0, 12);

    s_cpu_arc = make_gauge(g_card, 90, &s_cpu_val_lbl, "CPU");
    lv_obj_align(s_cpu_arc, LV_ALIGN_LEFT_MID, 2, 0);

    s_heap_arc = make_gauge(g_card, 90, &s_heap_val_lbl, "FREE");
    lv_obj_align(s_heap_arc, LV_ALIGN_RIGHT_MID, -2, 0);

    lv_obj_t *stats = ui_create_card(p, 206, 98, 14, 12);
    lv_obj_align(stats, LV_ALIGN_TOP_MID, 0, 136);

    s_vitals_fps_lbl = lv_label_create(stats);
    lv_obj_set_style_text_font(s_vitals_fps_lbl, &font_harmony_18, 0);
    lv_obj_set_style_text_color(s_vitals_fps_lbl, lv_color_hex(UI_TEXT), 0);
    lv_obj_align(s_vitals_fps_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    s_vitals_dma_lbl = lv_label_create(stats);
    lv_obj_set_style_text_font(s_vitals_dma_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(s_vitals_dma_lbl, lv_color_hex(UI_TEXT_BODY), 0);
    lv_obj_align(s_vitals_dma_lbl, LV_ALIGN_LEFT_MID, 0, 2);

    s_vitals_up_lbl = lv_label_create(stats);
    lv_obj_set_style_text_font(s_vitals_up_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(s_vitals_up_lbl, lv_color_hex(UI_TEXT_SUB), 0);
    lv_obj_align(s_vitals_up_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);
}

static void build_page3(lv_obj_t *p) {
    lv_obj_t *bat_card = ui_create_card(p, 206, 140, 14, 10);
    lv_obj_align(bat_card, LV_ALIGN_TOP_MID, 0, 12);

    s_bat_arc = lv_arc_create(bat_card);
    lv_obj_set_size(s_bat_arc, 106, 106);
    lv_arc_set_rotation(s_bat_arc, 135);
    lv_arc_set_bg_angles(s_bat_arc, 0, 270);
    lv_arc_set_range(s_bat_arc, 0, 100);
    lv_arc_set_value(s_bat_arc, 0);
    lv_obj_remove_style(s_bat_arc, NULL, LV_PART_KNOB);
    lv_obj_set_clickable(s_bat_arc, false);
    lv_obj_set_style_arc_width(s_bat_arc, 9, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_bat_arc, 9, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_bat_arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(s_bat_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_bat_arc, lv_color_hex(UI_TRACK), LV_PART_MAIN);
    lv_obj_align(s_bat_arc, LV_ALIGN_TOP_MID, 0, -2);

    s_bat_big_lbl = lv_label_create(s_bat_arc);
    lv_obj_set_style_text_font(s_bat_big_lbl, &font_harmony_28, 0);
    lv_obj_align(s_bat_big_lbl, LV_ALIGN_CENTER, 0, -2);

    s_bat_mv_lbl = lv_label_create(bat_card);
    lv_obj_set_style_text_font(s_bat_mv_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(s_bat_mv_lbl, lv_color_hex(UI_TEXT_BODY), 0);
    lv_obj_align(s_bat_mv_lbl, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_obj_t *left_tile = ui_create_card(p, 99, 70, 12, 10);
    lv_obj_align(left_tile, LV_ALIGN_TOP_LEFT, 17, 162);

    s_bat_chip_lbl = lv_label_create(left_tile);
    lv_obj_set_style_text_font(s_bat_chip_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(s_bat_chip_lbl, lv_color_hex(UI_TEXT), 0);
    lv_obj_align(s_bat_chip_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    s_bat_mm_lbl = lv_label_create(left_tile);
    lv_obj_set_style_text_font(s_bat_mm_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(s_bat_mm_lbl, lv_color_hex(UI_TEXT_SUB), 0);
    lv_obj_align(s_bat_mm_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_t *right_tile = ui_create_card(p, 99, 70, 12, 10);
    lv_obj_align(right_tile, LV_ALIGN_TOP_RIGHT, -17, 162);

    s_aud_state_lbl = lv_label_create(right_tile);
    lv_obj_set_style_text_font(s_aud_state_lbl, &font_harmony_14, 0);
    lv_obj_align(s_aud_state_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    s_aud_vol_lbl = lv_label_create(right_tile);
    lv_obj_set_style_text_font(s_aud_vol_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(s_aud_vol_lbl, lv_color_hex(UI_TEXT_SUB), 0);
    lv_obj_align(s_aud_vol_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);
}

void ui_home_enter(lv_obj_t *viewport) {
    s_pager = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_pager);
    lv_obj_set_size(s_pager, UI_SCREEN_W, UI_VIEWPORT_H);
    lv_obj_set_pos(s_pager, 0, 0);
    lv_obj_set_flex_flow(s_pager, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(s_pager, 0, 0);
    lv_obj_set_style_pad_row(s_pager, 0, 0);
    lv_obj_set_scrollbar_mode(s_pager, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(s_pager, true);

    build_page0(make_subpage(s_pager));
    build_page1(make_subpage(s_pager));
    build_page2(make_subpage(s_pager));
    build_page3(make_subpage(s_pager));

    lv_obj_t *rail = lv_obj_create(viewport);
    lv_obj_remove_style_all(rail);
    lv_obj_set_size(rail, 8, 56);
    lv_obj_set_flex_flow(rail, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(rail, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(rail, 5, 0);
    lv_obj_align(rail, LV_ALIGN_RIGHT_MID, -4, 0);

    for (int i = 0; i < HOME_PAGE_COUNT; i++) {
        lv_obj_t *d = lv_obj_create(rail);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, 4, 6);
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        s_dots[i] = d;
    }

    refresh_all_pages();
    update_page_dots(false);
    lv_obj_scroll_to_y(s_pager, s_page * UI_VIEWPORT_H, LV_ANIM_OFF);
}

void ui_home_exit(void) {
    if (s_sec_fill) {
        lv_anim_delete(s_sec_fill, anim_w_cb);
    }
    for (int i = 0; i < HOME_PAGE_COUNT; i++) {
        if (s_dots[i]) {
            lv_anim_delete(s_dots[i], anim_h_cb);
            s_dots[i] = NULL;
        }
    }
    s_pager = NULL;
    s_hour_lbl = NULL;
    s_colon_lbl = NULL;
    s_min_lbl = NULL;
    s_sec_lbl = NULL;
    s_date_lbl = NULL;
    s_sec_fill = NULL;
    s_glance_lbl = NULL;
    s_apps_cue_lbl = NULL;
    s_cal_day_num = NULL;
    s_cal_wday_lbl = NULL;
    s_cal_mon_lbl = NULL;
    for (int i = 0; i < 7; i++) {
        s_cal_week_pills[i] = NULL;
        s_cal_week_nums[i] = NULL;
    }
    s_cal_prog_lbl = NULL;
    s_cal_prog_fill = NULL;
    s_cpu_arc = NULL;
    s_cpu_val_lbl = NULL;
    s_heap_arc = NULL;
    s_heap_val_lbl = NULL;
    s_vitals_fps_lbl = NULL;
    s_vitals_dma_lbl = NULL;
    s_vitals_up_lbl = NULL;
    s_bat_arc = NULL;
    s_bat_big_lbl = NULL;
    s_bat_mv_lbl = NULL;
    s_bat_chip_lbl = NULL;
    s_bat_mm_lbl = NULL;
    s_aud_state_lbl = NULL;
    s_aud_vol_lbl = NULL;
}

static void scroll_to_page(int next_page) {
    s_page = (next_page + HOME_PAGE_COUNT) % HOME_PAGE_COUNT;
    if (s_pager) {
        lv_obj_scroll_to_y(s_pager, s_page * UI_VIEWPORT_H, LV_ANIM_ON);
    }
    update_page_dots(true);
    ui_shell_set_status_title(NULL);
}

void ui_home_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
        if (s_page != 0) {
            scroll_to_page(0);
        }
        return;
    }
    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP) {
        scroll_to_page(s_page - 1);
    } else if (btn == BSP_BTN_DOWN) {
        scroll_to_page(s_page + 1);
    } else if (btn == BSP_BTN_OK) {
        ui_shell_open_menu();
    }
}

void ui_home_on_tick(void) {
    refresh_all_pages();
}

void ui_home_refresh_theme(void) {
    refresh_all_pages();
    update_page_dots(false);
}

const char *ui_home_status_label(void) {
    if (s_page == 0) return "RELIQUARY";
    return "";
}
