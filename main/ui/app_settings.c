#include "ui_app.h"
#include "ui_theme.h"
#include "app_settings.h"
#include "i18n.h"
#include "rtc_clock.h"
#include <stdbool.h>
#include <stdio.h>
#include <time.h>

typedef enum {
    SET_BACKLIGHT = 0,
    SET_VOLUME,
    SET_APPEARANCE,
    SET_ACCENT,
    SET_CLOCK_THEME,
    SET_LANGUAGE,
    SET_SYSMON,
    SET_TIME,
    SET_DATE,
    SET_AUTODIM,
    SET_RESET,
    SET_COUNT,
} setting_row_t;

typedef enum {
    EDIT_NONE = 0,
    EDIT_BL,
    EDIT_VOL,
    EDIT_TIME_H,
    EDIT_TIME_M,
    EDIT_DATE_Y,
    EDIT_DATE_M,
    EDIT_DATE_D,
    EDIT_RESET_CONFIRM,
} edit_state_t;

#define ROW_H       44
#define ROW_GAP     6
#define PAD_TOP     8
#define PAD_BOT     12
#define RAIL_H      180
#define THUMB_H     28

static int s_selected = 0;
static edit_state_t s_edit = EDIT_NONE;

static int s_edit_hour = 0;
static int s_edit_min = 0;
static int s_edit_year = 2026;
static int s_edit_mon = 1;
static int s_edit_day = 1;

static lv_obj_t *s_list;
static lv_obj_t *s_rows[SET_COUNT];
static lv_obj_t *s_names[SET_COUNT];
static lv_obj_t *s_vals[SET_COUNT];
static lv_obj_t *s_thumb;

static void anim_y_cb(void *obj, int32_t y) {
    lv_obj_set_y((lv_obj_t *)obj, y);
}

static const char *sysmon_label(uint8_t mode) {
    switch (mode) {
    case SYSMON_MODE_OFF:  return i18n_str(STR_SYSMON_OFF);
    case SYSMON_MODE_PERF: return i18n_str(STR_SYSMON_PERF);
    default:               return i18n_str(STR_SYSMON_BOTH);
    }
}

static const char *autodim_label(uint8_t idx) {
    if (idx == 0U) return i18n_str(STR_DIM_OFF);
    static const char *const secs[4] = { "", "30s", "60s", "120s" };
    return secs[idx < 4U ? idx : 0U];
}

static void refresh_values(void) {
    const app_settings_t *cfg = app_settings_get();
    struct tm t;
    rtc_clock_get(&t);

    if (s_vals[SET_BACKLIGHT]) {
        lv_label_set_text_fmt(s_vals[SET_BACKLIGHT], "%s%u%%%s",
                              s_edit == EDIT_BL ? "[" : "",
                              (unsigned)cfg->backlight_pct,
                              s_edit == EDIT_BL ? "]" : "");
    }
    if (s_vals[SET_VOLUME]) {
        lv_label_set_text_fmt(s_vals[SET_VOLUME], "%s%u%%%s",
                              s_edit == EDIT_VOL ? "[" : "",
                              (unsigned)cfg->volume_pct,
                              s_edit == EDIT_VOL ? "]" : "");
    }
    if (s_vals[SET_APPEARANCE]) {
        lv_label_set_text(s_vals[SET_APPEARANCE],
                          cfg->dark_mode ? i18n_str(STR_THEME_DARK) : i18n_str(STR_THEME_LIGHT));
    }
    if (s_vals[SET_ACCENT]) {
        lv_label_set_text(s_vals[SET_ACCENT], app_settings_accent_name(cfg->accent_idx));
    }
    if (s_vals[SET_CLOCK_THEME]) {
        lv_label_set_text(s_vals[SET_CLOCK_THEME], i18n_clock_theme_name(cfg->clock_theme));
    }
    if (s_vals[SET_LANGUAGE]) {
        lv_label_set_text(s_vals[SET_LANGUAGE], i18n_lang_name(cfg->language));
    }
    if (s_vals[SET_SYSMON]) {
        lv_label_set_text(s_vals[SET_SYSMON], sysmon_label(cfg->sysmon_mode));
    }
    if (s_vals[SET_TIME]) {
        if (s_edit == EDIT_TIME_H) {
            lv_label_set_text_fmt(s_vals[SET_TIME], "[%02d]:%02d", s_edit_hour, s_edit_min);
        } else if (s_edit == EDIT_TIME_M) {
            lv_label_set_text_fmt(s_vals[SET_TIME], "%02d:[%02d]", s_edit_hour, s_edit_min);
        } else {
            lv_label_set_text_fmt(s_vals[SET_TIME], "%02d:%02d", t.tm_hour, t.tm_min);
        }
    }
    if (s_vals[SET_DATE]) {
        if (s_edit == EDIT_DATE_Y) {
            lv_label_set_text_fmt(s_vals[SET_DATE], "[%04d]-%02d-%02d",
                                  s_edit_year, s_edit_mon, s_edit_day);
        } else if (s_edit == EDIT_DATE_M) {
            lv_label_set_text_fmt(s_vals[SET_DATE], "%04d-[%02d]-%02d",
                                  s_edit_year, s_edit_mon, s_edit_day);
        } else if (s_edit == EDIT_DATE_D) {
            lv_label_set_text_fmt(s_vals[SET_DATE], "%04d-%02d-[%02d]",
                                  s_edit_year, s_edit_mon, s_edit_day);
        } else {
            lv_label_set_text_fmt(s_vals[SET_DATE], "%04d-%02d-%02d",
                                  t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
        }
    }
    if (s_vals[SET_AUTODIM]) {
        lv_label_set_text(s_vals[SET_AUTODIM], autodim_label(cfg->auto_dim_idx));
    }
    if (s_vals[SET_RESET]) {
        lv_label_set_text(s_vals[SET_RESET],
                          s_edit == EDIT_RESET_CONFIRM ? i18n_str(STR_SET_CONFIRM)
                                                       : i18n_str(STR_SET_RESTORE));
    }
}

static void refresh_selection(bool animate) {
    const lv_color_t accent = ui_accent_color();
    const bool editing = (s_edit != EDIT_NONE);

    for (int i = 0; i < SET_COUNT; i++) {
        if (!s_rows[i]) continue;
        const bool sel = (i == s_selected);
        lv_obj_set_style_bg_color(s_rows[i], sel ? ui_card_sel_color() : ui_card_color(), 0);
        lv_obj_set_style_border_color(
            s_rows[i],
            sel ? (editing ? ui_amber_color() : accent) : ui_border_color(), 0);
        lv_obj_set_style_text_color(s_names[i], sel ? ui_text_color() : ui_text_body_color(), 0);
        lv_color_t vc = ui_text_sub_color();
        if (sel) vc = editing ? ui_amber_color() : accent;
        if (i == SET_RESET && s_edit == EDIT_RESET_CONFIRM) vc = ui_red_color();
        lv_obj_set_style_text_color(s_vals[i], vc, 0);
    }

    if (s_list) {
        int32_t item_y = PAD_TOP + s_selected * (ROW_H + ROW_GAP);
        int32_t scroll_y = item_y - (UI_VIEWPORT_H / 2) + (ROW_H / 2);
        const int32_t total_h = PAD_TOP + PAD_BOT + SET_COUNT * ROW_H + (SET_COUNT - 1) * ROW_GAP;
        const int32_t max_scroll = total_h > UI_VIEWPORT_H ? (total_h - UI_VIEWPORT_H) : 0;
        if (scroll_y < 0) scroll_y = 0;
        if (scroll_y > max_scroll) scroll_y = max_scroll;
        lv_obj_scroll_to_y(s_list, scroll_y, animate ? LV_ANIM_ON : LV_ANIM_OFF);
    }

    if (s_thumb) {
        const int32_t max_y = RAIL_H - THUMB_H;
        const int32_t target_y = (s_selected * max_y) / (SET_COUNT - 1);
        lv_obj_set_style_bg_color(s_thumb, accent, 0);
        lv_anim_delete(s_thumb, anim_y_cb);
        if (animate) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, s_thumb);
            lv_anim_set_values(&a, lv_obj_get_y(s_thumb), target_y);
            lv_anim_set_duration(&a, 140);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
            lv_anim_set_exec_cb(&a, anim_y_cb);
            lv_anim_start(&a);
        } else {
            lv_obj_set_y(s_thumb, target_y);
        }
    }
}

static void settings_enter(lv_obj_t *viewport) {
    static const str_id_t title_ids[SET_COUNT] = {
        STR_SET_BRIGHTNESS,
        STR_SET_VOLUME,
        STR_SET_APPEARANCE,
        STR_SET_ACCENT,
        STR_SET_CLOCK_THEME,
        STR_SET_LANGUAGE,
        STR_SET_SYSMON,
        STR_SET_TIME,
        STR_SET_DATE,
        STR_SET_AUTODIM,
        STR_SET_DEFAULTS,
    };

    s_edit = EDIT_NONE;

    s_list = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, 228, UI_VIEWPORT_H);
    lv_obj_set_pos(s_list, 0, 0);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_top(s_list, PAD_TOP, 0);
    lv_obj_set_style_pad_bottom(s_list, PAD_BOT, 0);
    lv_obj_set_style_pad_left(s_list, 14, 0);
    lv_obj_set_style_pad_right(s_list, 8, 0);
    lv_obj_set_style_pad_row(s_list, ROW_GAP, 0);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(s_list, true);

    for (int i = 0; i < SET_COUNT; i++) {
        lv_obj_t *row = ui_create_card(s_list, 202, ROW_H, 10, 10);
        lv_obj_t *name = lv_label_create(row);
        lv_label_set_text(name, i18n_str(title_ids[i]));
        lv_obj_set_style_text_font(name, &font_sarasa_14, 0);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, 0);

        lv_obj_t *val = lv_label_create(row);
        lv_label_set_text(val, "");
        lv_obj_set_style_text_font(val, &font_sarasa_14, 0);
        lv_obj_align(val, LV_ALIGN_RIGHT_MID, 0, 0);

        s_rows[i] = row;
        s_names[i] = name;
        s_vals[i] = val;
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

    refresh_values();
    refresh_selection(false);
    ui_shell_set_footer_hint(i18n_str(STR_HINT_SETTINGS));
}

static void settings_exit(void) {
    if (s_thumb) {
        lv_anim_delete(s_thumb, anim_y_cb);
        s_thumb = NULL;
    }
    s_list = NULL;
    for (int i = 0; i < SET_COUNT; i++) {
        s_rows[i] = NULL;
        s_names[i] = NULL;
        s_vals[i] = NULL;
    }
    s_edit = EDIT_NONE;
}

static void adjust_edit(int delta) {
    const app_settings_t *cfg = app_settings_get();
    if (s_edit == EDIT_BL) {
        int v = (int)cfg->backlight_pct + delta * 10;
        if (v < 10) v = 10;
        if (v > 100) v = 100;
        app_settings_set_backlight((uint8_t)v);
    } else if (s_edit == EDIT_VOL) {
        int v = (int)cfg->volume_pct + delta * 10;
        if (v < 10) v = 10;
        if (v > 100) v = 100;
        app_settings_set_volume((uint8_t)v);
    } else if (s_edit == EDIT_TIME_H) {
        s_edit_hour = (s_edit_hour + delta + 24) % 24;
    } else if (s_edit == EDIT_TIME_M) {
        s_edit_min = (s_edit_min + delta + 60) % 60;
    } else if (s_edit == EDIT_DATE_Y) {
        s_edit_year += delta;
        if (s_edit_year < 2024) s_edit_year = 2099;
        if (s_edit_year > 2099) s_edit_year = 2024;
        const int md = rtc_days_in_month(s_edit_year, s_edit_mon);
        if (s_edit_day > md) s_edit_day = md;
    } else if (s_edit == EDIT_DATE_M) {
        s_edit_mon = ((s_edit_mon - 1 + delta + 12) % 12) + 1;
        const int md = rtc_days_in_month(s_edit_year, s_edit_mon);
        if (s_edit_day > md) s_edit_day = md;
    } else if (s_edit == EDIT_DATE_D) {
        const int md = rtc_days_in_month(s_edit_year, s_edit_mon);
        s_edit_day = ((s_edit_day - 1 + delta + md) % md) + 1;
    }
    refresh_values();
}

static void handle_ok(void) {
    const app_settings_t *cfg = app_settings_get();

    if (s_edit == EDIT_BL || s_edit == EDIT_VOL) {
        s_edit = EDIT_NONE;
        app_settings_save();
        refresh_values();
        refresh_selection(false);
        return;
    }
    if (s_edit == EDIT_TIME_H) {
        s_edit = EDIT_TIME_M;
        refresh_values();
        return;
    }
    if (s_edit == EDIT_TIME_M) {
        rtc_clock_set_hm(s_edit_hour, s_edit_min);
        rtc_clock_mark_manual();
        s_edit = EDIT_NONE;
        refresh_values();
        refresh_selection(false);
        return;
    }
    if (s_edit == EDIT_DATE_Y) {
        s_edit = EDIT_DATE_M;
        refresh_values();
        return;
    }
    if (s_edit == EDIT_DATE_M) {
        s_edit = EDIT_DATE_D;
        refresh_values();
        return;
    }
    if (s_edit == EDIT_DATE_D) {
        rtc_clock_set_date(s_edit_year, s_edit_mon, s_edit_day);
        s_edit = EDIT_NONE;
        refresh_values();
        refresh_selection(false);
        return;
    }
    if (s_edit == EDIT_RESET_CONFIRM) {
        app_settings_reset_defaults();
        s_edit = EDIT_NONE;
        ui_shell_apply_theme();
        return;
    }

    struct tm t;
    rtc_clock_get(&t);
    switch ((setting_row_t)s_selected) {
    case SET_BACKLIGHT:
        s_edit = EDIT_BL;
        break;
    case SET_VOLUME:
        s_edit = EDIT_VOL;
        break;
    case SET_APPEARANCE:
        app_settings_set_dark_mode(!cfg->dark_mode);
        app_settings_save();
        ui_shell_apply_theme();
        return;
    case SET_ACCENT:
        app_settings_set_accent((uint8_t)((cfg->accent_idx + 1U) % APP_ACCENT_COUNT));
        app_settings_save();
        ui_shell_apply_theme();
        return;
    case SET_CLOCK_THEME:
        app_settings_set_clock_theme((uint8_t)((cfg->clock_theme + 1U) % APP_CLOCK_THEME_COUNT));
        app_settings_save();
        break;
    case SET_LANGUAGE:
        app_settings_set_language((uint8_t)((cfg->language + 1U) % APP_LANG_COUNT));
        app_settings_save();
        ui_shell_apply_theme();
        return;
    case SET_SYSMON:
        app_settings_set_sysmon((sysmon_mode_t)((cfg->sysmon_mode + 1U) % 3U));
        app_settings_save();
        ui_shell_apply_sysmon();
        break;
    case SET_TIME:
        s_edit_hour = t.tm_hour;
        s_edit_min = t.tm_min;
        s_edit = EDIT_TIME_H;
        break;
    case SET_DATE:
        s_edit_year = t.tm_year + 1900;
        s_edit_mon = t.tm_mon + 1;
        s_edit_day = t.tm_mday;
        s_edit = EDIT_DATE_Y;
        break;
    case SET_AUTODIM:
        app_settings_set_auto_dim((uint8_t)((cfg->auto_dim_idx + 1U) % 4U));
        app_settings_save();
        break;
    case SET_RESET:
        s_edit = EDIT_RESET_CONFIRM;
        break;
    default:
        break;
    }
    refresh_values();
    refresh_selection(false);
}

static void settings_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev != BSP_BTN_CLICK) return;

    if (s_edit == EDIT_RESET_CONFIRM && btn != BSP_BTN_OK) {
        s_edit = EDIT_NONE;
        refresh_values();
        refresh_selection(false);
        return;
    }

    if (s_edit != EDIT_NONE && (btn == BSP_BTN_UP || btn == BSP_BTN_DOWN)) {
        adjust_edit(btn == BSP_BTN_UP ? 1 : -1);
        return;
    }

    if (btn == BSP_BTN_UP) {
        s_selected = (s_selected - 1 + SET_COUNT) % SET_COUNT;
        refresh_selection(true);
    } else if (btn == BSP_BTN_DOWN) {
        s_selected = (s_selected + 1) % SET_COUNT;
        refresh_selection(true);
    } else if (btn == BSP_BTN_OK) {
        handle_ok();
    }
}

static void settings_on_tick(void) {
    if (s_edit == EDIT_NONE) {
        refresh_values();
    }
}

static void settings_preview(char *buf, size_t len) {
    const app_settings_t *cfg = app_settings_get();
    snprintf(buf, len, "%s · %s",
             cfg->dark_mode ? i18n_str(STR_THEME_DARK) : i18n_str(STR_THEME_LIGHT),
             i18n_lang_name(cfg->language));
}

const ui_app_desc_t g_app_settings = {
    .id = "settings",
    .title_id = STR_APP_SETTINGS,
    .subtitle_id = STR_SUB_SETTINGS,
    .icon = LV_SYMBOL_SETTINGS,
    .badge_color = 0xEAB308,
    .enter = settings_enter,
    .exit = settings_exit,
    .on_key = settings_on_key,
    .on_tick = settings_on_tick,
    .preview = settings_preview,
};
