#include "ui_app.h"
#include "ui_theme.h"
#include "app_settings.h"
#include "bt_proto.h"
#include "bt_service.h"
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_idf_version.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "i18n.h"
#include "net_service.h"
#include "nvs.h"
#include "rtc_clock.h"
#include "time_fmt.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

typedef enum {
    SUB_MAIN = 0,
    SUB_NETWORK,
    SUB_ABOUT,
} settings_subview_t;

typedef enum {
    SET_BACKLIGHT = 0,
    SET_VOLUME,
    SET_APPEARANCE,
    SET_ACCENT,
    SET_CLOCK_THEME,
    SET_TIME_FMT,
    SET_LANGUAGE,
    SET_SYSMON,
    SET_STATUS_CYCLE,
    SET_TIME,
    SET_DATE,
    SET_TIMEZONE,
    SET_DST,
    SET_NTP_SYNC,
    SET_AUTODIM,
    SET_NETWORK,
    SET_ABOUT,
    SET_RESET,
    SET_COUNT,
} setting_row_t;

typedef enum {
    NET_WIFI = 0,
    NET_SSID,
    NET_IP,
    NET_NTP_AUTO,
    NET_NTP_NOW,
    NET_BT,
    NET_BT_NAME,
    NET_NOTICE,
    NET_COUNT,
} net_row_t;

typedef enum {
    EDIT_NONE = 0,
    EDIT_BL,
    EDIT_VOL,
    EDIT_TIME_H,
    EDIT_TIME_M,
    EDIT_DATE_Y,
    EDIT_DATE_M,
    EDIT_DATE_D,
    EDIT_TZ,
    EDIT_RESET_CONFIRM,
} edit_state_t;

#define ROW_H            44
#define ROW_GAP          6
#define PAD_TOP          8
#define PAD_BOT          12
#define RAIL_H           180
#define THUMB_H          28
#define ABOUT_CARD_COUNT 4

static settings_subview_t s_subview = SUB_MAIN;
static int s_selected = 0;
static int s_net_sel = 0;
static int s_about_card = 0;
static edit_state_t s_edit = EDIT_NONE;

static int s_edit_hour = 0;
static int s_edit_min = 0;
static int s_edit_year = 2026;
static int s_edit_mon = 1;
static int s_edit_day = 1;

static bool s_styles_inited = false;
static lv_style_t s_st_row;
static lv_style_t s_st_row_sel;
static lv_style_t s_st_row_edit;
static lv_style_t s_st_name;
static lv_style_t s_st_name_sel;
static lv_style_t s_st_val;
static lv_style_t s_st_val_sel;
static lv_style_t s_st_val_edit;

static lv_obj_t *s_viewport;
static lv_obj_t *s_list;
static lv_obj_t *s_rail;
static lv_obj_t *s_thumb;

static lv_obj_t *s_rows[SET_COUNT];
static lv_obj_t *s_names[SET_COUNT];
static lv_obj_t *s_vals[SET_COUNT];

static lv_obj_t *s_net_rows[NET_COUNT];
static lv_obj_t *s_net_names[NET_COUNT];
static lv_obj_t *s_net_vals[NET_COUNT];

static lv_obj_t *s_about_cards[ABOUT_CARD_COUNT];

static void anim_y_cb(void *obj, int32_t y) {
    lv_obj_set_y((lv_obj_t *)obj, y);
}

static void sync_settings_styles(void) {
    if (!s_styles_inited) {
        lv_style_init(&s_st_row);
        lv_style_init(&s_st_row_sel);
        lv_style_init(&s_st_row_edit);
        lv_style_init(&s_st_name);
        lv_style_init(&s_st_name_sel);
        lv_style_init(&s_st_val);
        lv_style_init(&s_st_val_sel);
        lv_style_init(&s_st_val_edit);
        s_styles_inited = true;
    }

    const lv_color_t accent = ui_accent_color();
    const lv_color_t amber = ui_amber_color();

    lv_style_set_radius(&s_st_row, 10);
    lv_style_set_bg_opa(&s_st_row, LV_OPA_COVER);
    lv_style_set_bg_color(&s_st_row, ui_card_color());
    lv_style_set_border_width(&s_st_row, 1);
    lv_style_set_border_color(&s_st_row, ui_border_color());
    lv_style_set_pad_all(&s_st_row, 10);

    lv_style_set_bg_color(&s_st_row_sel, ui_card_sel_color());
    lv_style_set_border_color(&s_st_row_sel, accent);

    lv_style_set_bg_color(&s_st_row_edit, ui_card_sel_color());
    lv_style_set_border_color(&s_st_row_edit, amber);

    lv_style_set_text_font(&s_st_name, &font_sarasa_14);
    lv_style_set_text_color(&s_st_name, ui_text_body_color());
    lv_style_set_text_color(&s_st_name_sel, ui_text_color());

    lv_style_set_text_font(&s_st_val, &font_sarasa_14);
    lv_style_set_text_color(&s_st_val, ui_text_sub_color());
    lv_style_set_text_color(&s_st_val_sel, accent);
    lv_style_set_text_color(&s_st_val_edit, amber);
}

static lv_obj_t *make_styled_row(lv_obj_t *parent, int32_t w, int32_t h) {
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, w, h);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(row, false);
    lv_obj_add_style(row, &s_st_row, 0);
    lv_obj_add_style(row, &s_st_row_sel, LV_STATE_CHECKED);
    lv_obj_add_style(row, &s_st_row_edit, LV_STATE_USER_1);
    return row;
}

static void create_rail(lv_obj_t *parent) {
    s_rail = lv_obj_create(parent);
    lv_obj_remove_style_all(s_rail);
    lv_obj_set_size(s_rail, 3, RAIL_H);
    lv_obj_set_style_radius(s_rail, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_rail, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(s_rail, LV_OPA_COVER, 0);
    lv_obj_align(s_rail, LV_ALIGN_RIGHT_MID, -5, 0);

    s_thumb = lv_obj_create(s_rail);
    lv_obj_remove_style_all(s_thumb);
    lv_obj_set_size(s_thumb, 3, THUMB_H);
    lv_obj_set_style_radius(s_thumb, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_thumb, LV_OPA_COVER, 0);
}

static void update_thumb(int idx, int count, bool animate) {
    if (!s_thumb || count <= 1) return;
    const int32_t max_y = RAIL_H - THUMB_H;
    const int32_t target_y = (idx * max_y) / (count - 1);
    lv_obj_set_style_bg_color(s_thumb, ui_accent_color(), 0);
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

static const char *sb_cycle_label(uint8_t idx) {
    if (idx == 0U) return i18n_str(STR_SB_TITLE_ONLY);
    return (idx == 2U) ? "8s" : "4s";
}

static const char *wifi_state_label(net_wifi_state_t st) {
    switch (st) {
    case NET_WIFI_OFF:        return i18n_str(STR_SYSMON_OFF);
    case NET_WIFI_IDLE:       return i18n_str(STR_NET_ON);
    case NET_WIFI_CONNECTING: return i18n_str(STR_NET_CONNECTING);
    case NET_WIFI_CONNECTED:  return i18n_str(STR_NET_CONNECTED);
    default:                  return i18n_str(STR_NET_FAILED);
    }
}

static const char *ntp_state_label(net_ntp_state_t st, bool is_action) {
    switch (st) {
    case NET_NTP_SYNCING: return i18n_str(STR_NET_SYNCING);
    case NET_NTP_SYNCED:  return i18n_str(STR_NET_SYNCED);
    case NET_NTP_FAILED:  return i18n_str(STR_NET_FAILED);
    case NET_NTP_NO_WIFI: return i18n_str(STR_NET_NO_WIFI);
    default:              return i18n_str(is_action ? STR_NET_SYNC_BTN : STR_HOME_READY);
    }
}

static const char *bt_state_label(bt_conn_state_t st) {
    switch (st) {
    case BT_STATE_OFF:         return i18n_str(STR_SYSMON_OFF);
    case BT_STATE_ADVERTISING: return i18n_str(STR_NET_BT_ADV);
    case BT_STATE_CONNECTED:   return i18n_str(STR_NET_BT_CONN);
    case BT_STATE_AUTHED:      return i18n_str(STR_NET_BT_AUTH);
    default:                   return i18n_str(STR_SYSMON_OFF);
    }
}

static void clear_view_objs(void) {
    if (s_thumb) {
        lv_anim_delete(s_thumb, anim_y_cb);
        s_thumb = NULL;
    }
    s_rail = NULL;
    s_list = NULL;
    for (int i = 0; i < SET_COUNT; i++) {
        s_rows[i] = NULL;
        s_names[i] = NULL;
        s_vals[i] = NULL;
    }
    for (int i = 0; i < NET_COUNT; i++) {
        s_net_rows[i] = NULL;
        s_net_names[i] = NULL;
        s_net_vals[i] = NULL;
    }
    for (int i = 0; i < ABOUT_CARD_COUNT; i++) {
        s_about_cards[i] = NULL;
    }
    if (s_viewport) {
        lv_obj_clean(s_viewport);
    }
}

static void refresh_main_values(void) {
    const app_settings_t *cfg = app_settings_get();
    const bool use_24h = (cfg->time_24h != 0U);
    struct tm t;
    rtc_clock_get(&t);

    net_status_t net = {0};
    net_service_get_status(&net);
    bt_status_t bt = {0};
    bt_service_get_status(&bt);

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
    if (s_vals[SET_TIME_FMT]) {
        lv_label_set_text(s_vals[SET_TIME_FMT], use_24h ? "24h" : "12h");
    }
    if (s_vals[SET_LANGUAGE]) {
        lv_label_set_text(s_vals[SET_LANGUAGE], i18n_lang_name(cfg->language));
    }
    if (s_vals[SET_SYSMON]) {
        lv_label_set_text(s_vals[SET_SYSMON], sysmon_label(cfg->sysmon_mode));
    }
    if (s_vals[SET_STATUS_CYCLE]) {
        lv_label_set_text(s_vals[SET_STATUS_CYCLE], sb_cycle_label(cfg->status_bar_cycle));
    }
    if (s_vals[SET_TIME]) {
        if (s_edit == EDIT_TIME_H || s_edit == EDIT_TIME_M) {
            int dh = 0;
            const char *ampm = "";
            time_fmt_parts(s_edit_hour, use_24h, &dh, &ampm);
            if (use_24h) {
                lv_label_set_text_fmt(s_vals[SET_TIME],
                                      s_edit == EDIT_TIME_H ? "[%02d]:%02d" : "%02d:[%02d]",
                                      dh, s_edit_min);
            } else {
                lv_label_set_text_fmt(s_vals[SET_TIME],
                                      s_edit == EDIT_TIME_H ? "[%d]:%02d %s" : "%d:[%02d] %s",
                                      dh, s_edit_min, ampm);
            }
        } else {
            char tbuf[16];
            time_fmt_hm(t.tm_hour, t.tm_min, use_24h, tbuf, sizeof(tbuf));
            lv_label_set_text(s_vals[SET_TIME], tbuf);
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
    if (s_vals[SET_TIMEZONE]) {
        char tzbuf[20];
        time_fmt_utc_label(cfg->tz_offset_h, false, tzbuf, sizeof(tzbuf));
        if (s_edit == EDIT_TZ) {
            lv_label_set_text_fmt(s_vals[SET_TIMEZONE], "[%s]", tzbuf);
        } else {
            lv_label_set_text(s_vals[SET_TIMEZONE], tzbuf);
        }
    }
    if (s_vals[SET_DST]) {
        lv_label_set_text(s_vals[SET_DST],
                          cfg->dst_enabled ? i18n_str(STR_DST_PLUS1) : i18n_str(STR_SYSMON_OFF));
    }
    if (s_vals[SET_NTP_SYNC]) {
        lv_label_set_text(s_vals[SET_NTP_SYNC], ntp_state_label(net.ntp_state, true));
    }
    if (s_vals[SET_AUTODIM]) {
        lv_label_set_text(s_vals[SET_AUTODIM], autodim_label(cfg->auto_dim_idx));
    }
    if (s_vals[SET_NETWORK]) {
        const bool w = (net.wifi_state != NET_WIFI_OFF);
        const bool b = (bt.state != BT_STATE_OFF);
        if (w && b) {
            lv_label_set_text(s_vals[SET_NETWORK], "Wi-Fi+BT");
        } else if (net.wifi_state == NET_WIFI_CONNECTED) {
            lv_label_set_text(s_vals[SET_NETWORK], i18n_str(STR_NET_CONNECTED));
        } else if (w) {
            lv_label_set_text(s_vals[SET_NETWORK], "Wi-Fi");
        } else if (b) {
            lv_label_set_text(s_vals[SET_NETWORK], "BLE");
        } else {
            lv_label_set_text(s_vals[SET_NETWORK], i18n_str(STR_SYSMON_OFF));
        }
    }
    if (s_vals[SET_ABOUT]) {
        const esp_app_desc_t *desc = esp_app_get_description();
        lv_label_set_text_fmt(s_vals[SET_ABOUT], "v%s", desc ? desc->version : "?");
    }
    if (s_vals[SET_RESET]) {
        lv_label_set_text(s_vals[SET_RESET],
                          s_edit == EDIT_RESET_CONFIRM ? i18n_str(STR_SET_CONFIRM)
                                                       : i18n_str(STR_SET_RESTORE));
    }
}

static void refresh_main_selection(bool animate) {
    const bool editing = (s_edit != EDIT_NONE);

    for (int i = 0; i < SET_COUNT; i++) {
        if (!s_rows[i]) continue;
        const bool sel = (i == s_selected);
        const bool active_edit = sel && editing;
        lv_obj_set_state(s_rows[i], LV_STATE_CHECKED, sel && !active_edit);
        lv_obj_set_state(s_rows[i], LV_STATE_USER_1, active_edit);
        lv_obj_set_state(s_names[i], LV_STATE_CHECKED, sel);
        lv_obj_set_state(s_vals[i], LV_STATE_CHECKED, sel && !active_edit);
        lv_obj_set_state(s_vals[i], LV_STATE_USER_1, active_edit);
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
    update_thumb(s_selected, SET_COUNT, animate);
}

static lv_obj_t *create_scrollable_list(lv_obj_t *viewport) {
    lv_obj_t *list = lv_obj_create(viewport);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 228, UI_VIEWPORT_H);
    lv_obj_set_pos(list, 0, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_top(list, PAD_TOP, 0);
    lv_obj_set_style_pad_bottom(list, PAD_BOT, 0);
    lv_obj_set_style_pad_left(list, 14, 0);
    lv_obj_set_style_pad_right(list, 8, 0);
    lv_obj_set_style_pad_row(list, ROW_GAP, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(list, true);
    return list;
}

static void build_main_view(void) {
    static const str_id_t title_ids[SET_COUNT] = {
        STR_SET_BRIGHTNESS,
        STR_SET_VOLUME,
        STR_SET_APPEARANCE,
        STR_SET_ACCENT,
        STR_SET_CLOCK_THEME,
        STR_SET_TIME_FMT,
        STR_SET_LANGUAGE,
        STR_SET_SYSMON,
        STR_SET_STATUS_BAR,
        STR_SET_TIME,
        STR_SET_DATE,
        STR_SET_TIMEZONE,
        STR_SET_DST,
        STR_SET_NTP_SYNC,
        STR_SET_AUTODIM,
        STR_SET_NETWORK,
        STR_SET_ABOUT,
        STR_SET_DEFAULTS,
    };

    clear_view_objs();
    s_subview = SUB_MAIN;
    s_edit = EDIT_NONE;

    s_list = create_scrollable_list(s_viewport);
    for (int i = 0; i < SET_COUNT; i++) {
        lv_obj_t *row = make_styled_row(s_list, 202, ROW_H);

        lv_obj_t *name = lv_label_create(row);
        lv_label_set_text(name, i18n_str(title_ids[i]));
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_add_style(name, &s_st_name, 0);
        lv_obj_add_style(name, &s_st_name_sel, LV_STATE_CHECKED);

        lv_obj_t *val = lv_label_create(row);
        lv_label_set_text(val, "");
        lv_obj_align(val, LV_ALIGN_RIGHT_MID, 0, 0);
        lv_obj_add_style(val, &s_st_val, 0);
        lv_obj_add_style(val, &s_st_val_sel, LV_STATE_CHECKED);
        lv_obj_add_style(val, &s_st_val_edit, LV_STATE_USER_1);

        s_rows[i] = row;
        s_names[i] = name;
        s_vals[i] = val;
    }

    create_rail(s_viewport);
    refresh_main_values();
    refresh_main_selection(false);
    ui_shell_set_status_title(NULL);
    ui_shell_set_footer_hint(i18n_str(STR_HINT_SETTINGS));
}

static void refresh_net_view(bool animate) {
    const app_settings_t *cfg = app_settings_get();
    net_status_t net = {0};
    net_service_get_status(&net);
    bt_status_t bt = {0};
    bt_service_get_status(&bt);

    if (s_net_vals[NET_WIFI]) {
        lv_label_set_text(s_net_vals[NET_WIFI], wifi_state_label(net.wifi_state));
    }
    if (s_net_vals[NET_SSID]) {
        lv_label_set_text(s_net_vals[NET_SSID],
                          net.has_creds ? net.ssid : i18n_str(STR_NET_UNCONF));
    }
    if (s_net_vals[NET_IP]) {
        if (net.wifi_state == NET_WIFI_CONNECTED) {
            lv_label_set_text_fmt(s_net_vals[NET_IP], "%s", net.ip_str);
        } else {
            lv_label_set_text(s_net_vals[NET_IP], "--");
        }
    }
    if (s_net_vals[NET_NTP_AUTO]) {
        lv_label_set_text(s_net_vals[NET_NTP_AUTO],
                          cfg->ntp_auto ? i18n_str(STR_NET_AUTO) : i18n_str(STR_NET_MANUAL));
    }
    if (s_net_vals[NET_NTP_NOW]) {
        lv_label_set_text(s_net_vals[NET_NTP_NOW], ntp_state_label(net.ntp_state, true));
    }
    if (s_net_vals[NET_BT]) {
        lv_label_set_text(s_net_vals[NET_BT], bt_state_label(bt.state));
    }
    if (s_net_vals[NET_BT_NAME]) {
        lv_label_set_text(s_net_vals[NET_BT_NAME], bt.dev_name);
    }

    for (int i = 0; i < NET_COUNT; i++) {
        if (!s_net_rows[i]) continue;
        const bool sel = (i == s_net_sel);
        lv_obj_set_state(s_net_rows[i], LV_STATE_CHECKED, sel);
        if (s_net_names[i]) lv_obj_set_state(s_net_names[i], LV_STATE_CHECKED, sel);
        if (s_net_vals[i]) lv_obj_set_state(s_net_vals[i], LV_STATE_CHECKED, sel);
    }

    if (s_list && s_net_rows[s_net_sel]) {
        lv_obj_scroll_to_view(s_net_rows[s_net_sel], animate ? LV_ANIM_ON : LV_ANIM_OFF);
    }
    update_thumb(s_net_sel, NET_COUNT, animate);
}

static void build_network_view(void) {
    static const str_id_t net_titles[7] = {
        STR_NET_WIFI,
        STR_NET_SSID,
        STR_NET_IP,
        STR_NET_NTP_AUTO,
        STR_NET_NTP_NOW,
        STR_NET_BT,
        STR_NET_BT_NAME,
    };

    clear_view_objs();
    s_subview = SUB_NETWORK;
    s_net_sel = 0;

    s_list = create_scrollable_list(s_viewport);
    for (int i = 0; i < 7; i++) {
        lv_obj_t *row = make_styled_row(s_list, 202, ROW_H);

        lv_obj_t *name = lv_label_create(row);
        lv_label_set_text(name, i18n_str(net_titles[i]));
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_add_style(name, &s_st_name, 0);
        lv_obj_add_style(name, &s_st_name_sel, LV_STATE_CHECKED);

        lv_obj_t *val = lv_label_create(row);
        lv_label_set_text(val, "");
        lv_obj_set_width(val, 108);
        lv_label_set_long_mode(val, LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_obj_set_style_text_align(val, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(val, LV_ALIGN_RIGHT_MID, 0, 0);
        lv_obj_add_style(val, &s_st_val, 0);
        lv_obj_add_style(val, &s_st_val_sel, LV_STATE_CHECKED);

        s_net_rows[i] = row;
        s_net_names[i] = name;
        s_net_vals[i] = val;
    }

    bt_status_t bt = {0};
    bt_service_get_status(&bt);

    lv_obj_t *notice = make_styled_row(s_list, 202, LV_SIZE_CONTENT);
    lv_obj_set_layout(notice, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(notice, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(notice, 4, 0);

    lv_obj_t *nlbl = lv_label_create(notice);
    lv_label_set_text(nlbl, i18n_str(STR_NET_NOTICE));
    lv_obj_set_width(nlbl, 180);
    lv_label_set_long_mode(nlbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(nlbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(nlbl, ui_text_sub_color(), 0);

    lv_obj_t *sn_lbl = lv_label_create(notice);
    lv_label_set_text_fmt(sn_lbl, "%s: %s", i18n_str(STR_ABOUT_SN), bt.sn);
    lv_obj_set_width(sn_lbl, 180);
    lv_label_set_long_mode(sn_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(sn_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(sn_lbl, ui_accent_color(), 0);

    s_net_rows[NET_NOTICE] = notice;

    create_rail(s_viewport);
    refresh_net_view(false);
    ui_shell_set_status_title(i18n_str(STR_SET_NETWORK));
    ui_shell_set_footer_hint(i18n_str(STR_HINT_NETWORK));
}

static void update_about_focus(bool animate) {
    const lv_color_t accent = ui_accent_color();
    for (int i = 0; i < ABOUT_CARD_COUNT; i++) {
        if (!s_about_cards[i]) continue;
        lv_obj_set_style_border_color(s_about_cards[i],
                                      (i == s_about_card) ? accent : ui_border_color(), 0);
    }
    if (s_list && s_about_cards[s_about_card]) {
        lv_obj_scroll_to_view(s_about_cards[s_about_card], animate ? LV_ANIM_ON : LV_ANIM_OFF);
    }
    update_thumb(s_about_card, ABOUT_CARD_COUNT, animate);
}

static lv_obj_t *create_about_flex_card(lv_obj_t *parent, const char *heading) {
    lv_obj_t *card = ui_create_card(parent, 204, LV_SIZE_CONTENT, 12, 10);
    lv_obj_set_layout(card, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 4, 0);

    lv_obj_t *hdr = lv_label_create(card);
    lv_obj_set_width(hdr, 182);
    lv_label_set_long_mode(hdr, LV_LABEL_LONG_WRAP);
    lv_label_set_text(hdr, heading);
    lv_obj_set_style_text_font(hdr, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(hdr, ui_accent_color(), 0);
    return card;
}

static lv_obj_t *add_about_wrap_line(lv_obj_t *card, lv_color_t col) {
    lv_obj_t *lbl = lv_label_create(card);
    lv_obj_set_width(lbl, 182);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(lbl, col, 0);
    return lbl;
}

static void build_about_view(void) {
    clear_view_objs();
    s_subview = SUB_ABOUT;
    s_about_card = 0;

    s_list = create_scrollable_list(s_viewport);

    const esp_app_desc_t *desc = esp_app_get_description();
    esp_chip_info_t chip = {0};
    esp_chip_info(&chip);

    uint8_t mac[6] = {0};
    (void)esp_read_mac(mac, ESP_MAC_EFUSE_FACTORY);
    char sn_buf[16];
    bt_format_sn(mac, sn_buf);

    uint32_t flash_bytes = 0;
    (void)esp_flash_get_size(NULL, &flash_bytes);
    const uint32_t flash_mb = flash_bytes / (1024U * 1024U);

    nvs_stats_t nvs_st = {0};
    const char *part = app_settings_storage_partition();
    const bool has_stats = (nvs_get_stats(part, &nvs_st) == ESP_OK);

    net_status_t net = {0};
    net_service_get_status(&net);
    bt_status_t bt = {0};
    bt_service_get_status(&bt);
    const app_settings_t *cfg = app_settings_get();
    char tz_buf[20];
    time_fmt_utc_label(cfg->tz_offset_h, cfg->dst_enabled != 0U, tz_buf, sizeof(tz_buf));

    /* Card 0: Firmware */
    lv_obj_t *c0 = create_about_flex_card(s_list, i18n_str(STR_ABOUT_FW));
    s_about_cards[0] = c0;
    lv_label_set_text_fmt(add_about_wrap_line(c0, ui_text_color()),
                          "%s: v%s", i18n_str(STR_ABOUT_VER), desc ? desc->version : "?");
    lv_label_set_text_fmt(add_about_wrap_line(c0, ui_text_body_color()),
                          "%s: %s %s", i18n_str(STR_ABOUT_BUILD),
                          desc ? desc->date : "", desc ? desc->time : "");
    lv_label_set_text_fmt(add_about_wrap_line(c0, ui_text_sub_color()),
                          "ESP-IDF %s\nLVGL %d.%d.%d", esp_get_idf_version(),
                          LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);

    /* Card 1: Hardware & SN */
    lv_obj_t *c1 = create_about_flex_card(s_list, i18n_str(STR_ABOUT_HW));
    s_about_cards[1] = c1;
    lv_label_set_text_fmt(add_about_wrap_line(c1, ui_text_color()),
                          "ESP32-C3 rev %d.%d", chip.revision / 100, chip.revision % 100);
    lv_label_set_text_fmt(add_about_wrap_line(c1, ui_text_body_color()),
                          "%s: %s", i18n_str(STR_ABOUT_SN), sn_buf);
    lv_label_set_text_fmt(add_about_wrap_line(c1, ui_text_sub_color()),
                          "MAC: %02X:%02X:%02X:%02X:%02X:%02X",
                          mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    /* Card 2: Memory & Storage */
    lv_obj_t *c2 = create_about_flex_card(s_list, i18n_str(STR_ABOUT_MEM));
    s_about_cards[2] = c2;
    if (has_stats) {
        lv_label_set_text_fmt(add_about_wrap_line(c2, ui_text_color()),
                              "%s: %s (%u/%u)", i18n_str(STR_ABOUT_STORAGE), part,
                              (unsigned)nvs_st.used_entries, (unsigned)nvs_st.total_entries);
    } else {
        lv_label_set_text_fmt(add_about_wrap_line(c2, ui_text_color()),
                              "%s: %s (128 KB)", i18n_str(STR_ABOUT_STORAGE), part);
    }
    lv_label_set_text_fmt(add_about_wrap_line(c2, ui_text_body_color()),
                          "Flash: %lu MB · %s: %lu KB",
                          (unsigned long)flash_mb,
                          i18n_str(STR_ABOUT_DRAM),
                          (unsigned long)(esp_get_free_heap_size() / 1024U));

    /* Card 3: Connectivity & Time */
    lv_obj_t *c3 = create_about_flex_card(s_list, i18n_str(STR_ABOUT_CONN));
    s_about_cards[3] = c3;
    lv_label_set_text_fmt(add_about_wrap_line(c3, ui_text_color()),
                          "%s: %s (%s)", i18n_str(STR_NET_WIFI),
                          wifi_state_label(net.wifi_state),
                          net.wifi_state == NET_WIFI_CONNECTED ? net.ip_str : "--");
    lv_label_set_text_fmt(add_about_wrap_line(c3, ui_text_body_color()),
                          "BLE: %s (%s)", bt.dev_name, bt_state_label(bt.state));
    lv_label_set_text_fmt(add_about_wrap_line(c3, ui_text_sub_color()),
                          "%s: %s · %s: %s",
                          i18n_str(STR_SET_TIMEZONE), tz_buf,
                          i18n_str(STR_SET_NTP_SYNC), ntp_state_label(net.ntp_state, false));

    create_rail(s_viewport);
    update_about_focus(false);
    ui_shell_set_status_title(i18n_str(STR_SET_ABOUT));
    ui_shell_set_footer_hint(i18n_str(STR_HINT_ABOUT));
}

static void settings_enter(lv_obj_t *viewport) {
    sync_settings_styles();
    s_viewport = viewport;
    build_main_view();
}

static void settings_exit(void) {
    if (s_thumb) {
        lv_anim_delete(s_thumb, anim_y_cb);
        s_thumb = NULL;
    }
    s_rail = NULL;
    s_list = NULL;
    s_viewport = NULL;
    for (int i = 0; i < SET_COUNT; i++) {
        s_rows[i] = NULL;
        s_names[i] = NULL;
        s_vals[i] = NULL;
    }
    for (int i = 0; i < NET_COUNT; i++) {
        s_net_rows[i] = NULL;
        s_net_names[i] = NULL;
        s_net_vals[i] = NULL;
    }
    for (int i = 0; i < ABOUT_CARD_COUNT; i++) {
        s_about_cards[i] = NULL;
    }
    s_subview = SUB_MAIN;
    s_edit = EDIT_NONE;
}

static bool settings_on_back(void) {
    if (s_subview != SUB_MAIN) {
        build_main_view();
        return true;
    }
    if (s_edit != EDIT_NONE) {
        s_edit = EDIT_NONE;
        refresh_main_values();
        refresh_main_selection(false);
        return true;
    }
    return false;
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
    } else if (s_edit == EDIT_TZ) {
        int tz = (int)cfg->tz_offset_h + delta;
        if (tz < -12) tz = 14;
        if (tz > 14) tz = -12;
        app_settings_set_tz_offset((int8_t)tz);
        rtc_clock_apply_tz();
    }
    refresh_main_values();
}

static void handle_main_ok(void) {
    const app_settings_t *cfg = app_settings_get();

    if (s_edit == EDIT_BL || s_edit == EDIT_VOL || s_edit == EDIT_TZ) {
        s_edit = EDIT_NONE;
        app_settings_save();
        refresh_main_values();
        refresh_main_selection(false);
        return;
    }
    if (s_edit == EDIT_TIME_H) {
        s_edit = EDIT_TIME_M;
        refresh_main_values();
        return;
    }
    if (s_edit == EDIT_TIME_M) {
        rtc_clock_set_hm(s_edit_hour, s_edit_min);
        s_edit = EDIT_NONE;
        refresh_main_values();
        refresh_main_selection(false);
        return;
    }
    if (s_edit == EDIT_DATE_Y) {
        s_edit = EDIT_DATE_M;
        refresh_main_values();
        return;
    }
    if (s_edit == EDIT_DATE_M) {
        s_edit = EDIT_DATE_D;
        refresh_main_values();
        return;
    }
    if (s_edit == EDIT_DATE_D) {
        rtc_clock_set_date(s_edit_year, s_edit_mon, s_edit_day);
        s_edit = EDIT_NONE;
        refresh_main_values();
        refresh_main_selection(false);
        return;
    }
    if (s_edit == EDIT_RESET_CONFIRM) {
        app_settings_reset_defaults();
        rtc_clock_apply_tz();
        net_service_set_wifi_enabled(false);
        bt_service_set_enabled(false);
        s_edit = EDIT_NONE;
        ui_shell_apply_theme();
        ui_shell_refresh_status();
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
    case SET_TIME_FMT:
        app_settings_set_time_24h(!cfg->time_24h);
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
    case SET_STATUS_CYCLE:
        app_settings_set_status_bar_cycle(
            (uint8_t)((cfg->status_bar_cycle + 1U) % APP_SB_CYCLE_COUNT));
        app_settings_save();
        ui_shell_refresh_status();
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
    case SET_TIMEZONE:
        s_edit = EDIT_TZ;
        break;
    case SET_DST:
        app_settings_set_dst_enabled(!cfg->dst_enabled);
        app_settings_save();
        rtc_clock_apply_tz();
        break;
    case SET_NTP_SYNC:
        (void)net_service_sync_ntp_now();
        break;
    case SET_AUTODIM:
        app_settings_set_auto_dim((uint8_t)((cfg->auto_dim_idx + 1U) % 4U));
        app_settings_save();
        break;
    case SET_NETWORK:
        build_network_view();
        return;
    case SET_ABOUT:
        build_about_view();
        return;
    case SET_RESET:
        s_edit = EDIT_RESET_CONFIRM;
        break;
    default:
        break;
    }
    refresh_main_values();
    refresh_main_selection(false);
}

static void settings_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev != BSP_BTN_CLICK) return;

    if (s_subview == SUB_NETWORK) {
        if (btn == BSP_BTN_UP) {
            s_net_sel = (s_net_sel - 1 + NET_COUNT) % NET_COUNT;
            refresh_net_view(true);
        } else if (btn == BSP_BTN_DOWN) {
            s_net_sel = (s_net_sel + 1) % NET_COUNT;
            refresh_net_view(true);
        } else if (btn == BSP_BTN_OK) {
            const app_settings_t *cfg = app_settings_get();
            if (s_net_sel == NET_WIFI) {
                net_service_set_wifi_enabled(!cfg->wifi_enabled);
                app_settings_save();
                refresh_net_view(false);
                ui_shell_refresh_status();
            } else if (s_net_sel == NET_NTP_AUTO) {
                app_settings_set_ntp_auto(!cfg->ntp_auto);
                app_settings_save();
                refresh_net_view(false);
            } else if (s_net_sel == NET_NTP_NOW) {
                (void)net_service_sync_ntp_now();
                refresh_net_view(false);
            } else if (s_net_sel == NET_BT) {
                bt_service_set_enabled(!cfg->bt_enabled);
                app_settings_save();
                refresh_net_view(false);
                ui_shell_refresh_status();
            }
        }
        return;
    }

    if (s_subview == SUB_ABOUT) {
        if (btn == BSP_BTN_UP) {
            s_about_card = (s_about_card - 1 + ABOUT_CARD_COUNT) % ABOUT_CARD_COUNT;
            update_about_focus(true);
        } else if (btn == BSP_BTN_DOWN) {
            s_about_card = (s_about_card + 1) % ABOUT_CARD_COUNT;
            update_about_focus(true);
        } else if (btn == BSP_BTN_OK) {
            build_main_view();
        }
        return;
    }

    if (s_edit == EDIT_RESET_CONFIRM && btn != BSP_BTN_OK) {
        s_edit = EDIT_NONE;
        refresh_main_values();
        refresh_main_selection(false);
        return;
    }

    if (s_edit != EDIT_NONE && (btn == BSP_BTN_UP || btn == BSP_BTN_DOWN)) {
        adjust_edit(btn == BSP_BTN_UP ? 1 : -1);
        return;
    }

    if (btn == BSP_BTN_UP) {
        s_selected = (s_selected - 1 + SET_COUNT) % SET_COUNT;
        refresh_main_selection(true);
    } else if (btn == BSP_BTN_DOWN) {
        s_selected = (s_selected + 1) % SET_COUNT;
        refresh_main_selection(true);
    } else if (btn == BSP_BTN_OK) {
        handle_main_ok();
    }
}

static void settings_on_tick(void) {
    if (s_subview == SUB_MAIN && s_edit == EDIT_NONE) {
        refresh_main_values();
    } else if (s_subview == SUB_NETWORK) {
        refresh_net_view(false);
    }
}

static void settings_preview(char *buf, size_t len) {
    const app_settings_t *cfg = app_settings_get();
    snprintf(buf, len, "%s · %s",
             cfg->time_24h ? "24h" : "12h",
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
    .on_back = settings_on_back,
};
