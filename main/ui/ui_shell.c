#include "ui_app.h"
#include "ui_theme.h"
#include "app_settings.h"
#include "battery_service.h"
#include "bsp_display.h"
#include "bt_service.h"
#include "esp_log.h"
#include "esp_system.h"
#include "i18n.h"
#include "net_service.h"
#include "pet_storage.h"
#include "rtc_clock.h"
#include "time_fmt.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef enum {
    UI_MODE_HOME = 0,
    UI_MODE_MENU,
    UI_MODE_APP,
} ui_mode_t;

#define VIEW_SLIDE_MS 200U

static bool s_audio_ready = false;
static ui_mode_t s_mode = UI_MODE_HOME;
static int s_active_app = -1;
static bool s_fullscreen = false;

static lv_obj_t *s_root_scr;
static lv_obj_t *s_status_bar;
static lv_obj_t *s_status_dot;
static lv_obj_t *s_status_lbl;
static lv_obj_t *s_status_right;
static lv_obj_t *s_rec_pill;
static lv_obj_t *s_rec_lbl;
static lv_obj_t *s_bt_icon_lbl;
static lv_obj_t *s_wifi_icon_lbl;
static lv_obj_t *s_bat_icon_lbl;
static lv_obj_t *s_bat_pct_lbl;

static lv_obj_t *s_viewport;
static lv_obj_t *s_active_view;
static lv_obj_t *s_outgoing_view;
static lv_obj_t *s_footer_hint;

static char s_custom_title[32];
static char s_footer_text[48];
static bool s_rec_active = false;

static char s_last_status_str[48];
static int s_last_bat_soc = -2;
static int s_last_bat_state = -1;
static int s_last_wifi_state = -1;
static int s_last_bt_state = -1;

static uint32_t s_idle_sec = 0;
static uint32_t s_status_cycle_sec = 0;
static bool s_is_dimmed = false;
static bool s_wake_swallow = false;

bool ui_is_audio_ready(void) {
    return s_audio_ready;
}

void ui_set_audio_ready(bool ready) {
    s_audio_ready = ready;
}

static void anim_x_cb(void *obj, int32_t x) {
    lv_obj_set_x((lv_obj_t *)obj, x);
}

static void outgoing_anim_done_cb(lv_anim_t *a) {
    lv_obj_t *obj = (lv_obj_t *)a->var;
    if (obj == s_outgoing_view) {
        s_outgoing_view = NULL;
    }
    if (obj) {
        lv_obj_delete(obj);
    }
}

static void refresh_status_bar(void) {
    if (!s_root_scr || s_fullscreen) return;

    struct tm tm_now;
    rtc_clock_get(&tm_now);
    const bool use_24h = (app_settings_get()->time_24h != 0U);
    char tbuf[16];
    time_fmt_hm(tm_now.tm_hour, tm_now.tm_min, use_24h, tbuf, sizeof(tbuf));

    const uint32_t cyc = app_settings_status_cycle_sec();
    const bool show_time = (cyc > 0U) && (((s_status_cycle_sec / cyc) & 1U) != 0U);

    char next_status[48];
    if (s_mode == UI_MODE_HOME) {
        const char *home_lbl = ui_home_status_label();
        if (home_lbl && home_lbl[0] != '\0') {
            snprintf(next_status, sizeof(next_status), "%s", show_time ? tbuf : home_lbl);
        } else {
            snprintf(next_status, sizeof(next_status), "%s", tbuf);
        }
    } else if (s_mode == UI_MODE_MENU) {
        if (cyc > 0U) {
            snprintf(next_status, sizeof(next_status), "%s",
                     show_time ? tbuf : i18n_str(STR_SHELL_APPS));
        } else {
            snprintf(next_status, sizeof(next_status), "%s · %s", i18n_str(STR_SHELL_APPS), tbuf);
        }
    } else if (show_time) {
        snprintf(next_status, sizeof(next_status), "%s", tbuf);
    } else if (s_custom_title[0] != '\0') {
        snprintf(next_status, sizeof(next_status), "%s", s_custom_title);
    } else {
        const ui_app_desc_t *app = ui_menu_get_app(s_active_app);
        snprintf(next_status, sizeof(next_status), "%s", app ? i18n_str(app->title_id) : "APP");
    }

    if (strcmp(next_status, s_last_status_str) != 0) {
        snprintf(s_last_status_str, sizeof(s_last_status_str), "%s", next_status);
        lv_label_set_text(s_status_lbl, next_status);
    }

    battery_snapshot_t bat;
    battery_service_get(&bat);
    const int cur_soc = (bat.state == BATTERY_STATE_READY && bat.soc >= 0) ? bat.soc : -1;
    const int cur_state = (int)bat.state;
    if (cur_soc != s_last_bat_soc || cur_state != s_last_bat_state) {
        s_last_bat_soc = cur_soc;
        s_last_bat_state = cur_state;
        if (cur_soc >= 0) {
            lv_color_t c = ui_green_color();
            const char *sym = LV_SYMBOL_BATTERY_FULL;
            if (cur_soc <= 15) {
                c = ui_red_color();
                sym = LV_SYMBOL_BATTERY_EMPTY;
            } else if (cur_soc <= 30) {
                c = ui_amber_color();
                sym = LV_SYMBOL_BATTERY_1;
            } else if (cur_soc <= 60) {
                sym = LV_SYMBOL_BATTERY_2;
            } else if (cur_soc <= 85) {
                sym = LV_SYMBOL_BATTERY_3;
            }
            lv_label_set_text(s_bat_icon_lbl, sym);
            lv_obj_set_style_text_color(s_bat_icon_lbl, c, 0);
            lv_label_set_text_fmt(s_bat_pct_lbl, "%d%%", cur_soc);
            lv_obj_set_style_text_color(s_bat_pct_lbl, c, 0);
        } else {
            lv_label_set_text(s_bat_icon_lbl, LV_SYMBOL_BATTERY_EMPTY);
            lv_obj_set_style_text_color(s_bat_icon_lbl, ui_text_dim_color(), 0);
            lv_label_set_text(s_bat_pct_lbl, "--");
            lv_obj_set_style_text_color(s_bat_pct_lbl, ui_text_dim_color(), 0);
        }
    }

    net_status_t net;
    net_service_get_status(&net);
    const int cur_wifi = (int)net.wifi_state;
    if (s_wifi_icon_lbl && cur_wifi != s_last_wifi_state) {
        s_last_wifi_state = cur_wifi;
        if (net.wifi_state == NET_WIFI_OFF) {
            lv_obj_set_hidden(s_wifi_icon_lbl, true);
        } else {
            lv_color_t wc = ui_blue_color();
            if (net.wifi_state == NET_WIFI_CONNECTED) {
                wc = ui_green_color();
            } else if (net.wifi_state == NET_WIFI_CONNECTING) {
                wc = ui_amber_color();
            } else if (net.wifi_state == NET_WIFI_FAILED) {
                wc = ui_red_color();
            }
            lv_obj_set_style_text_color(s_wifi_icon_lbl, wc, 0);
            lv_obj_set_style_text_opa(s_wifi_icon_lbl, LV_OPA_COVER, 0);
            lv_obj_set_hidden(s_wifi_icon_lbl, false);
        }
    }

    bt_status_t bt;
    bt_service_get_status(&bt);
    const int cur_bt = (int)bt.state;
    if (s_bt_icon_lbl && cur_bt != s_last_bt_state) {
        s_last_bt_state = cur_bt;
        if (bt.state == BT_STATE_OFF) {
            lv_obj_set_hidden(s_bt_icon_lbl, true);
        } else {
            lv_color_t bc = ui_blue_color();
            if (bt.state == BT_STATE_CONNECTED) bc = ui_accent_color();
            else if (bt.state == BT_STATE_AUTHED) bc = ui_green_color();
            lv_obj_set_style_text_color(s_bt_icon_lbl, bc, 0);
            lv_obj_set_hidden(s_bt_icon_lbl, false);
        }
    }
}

static void refresh_footer_visibility(void) {
    if (!s_footer_hint) return;
    if (s_fullscreen) {
        lv_obj_set_hidden(s_footer_hint, true);
        return;
    }
    const sysmon_mode_t sm = (sysmon_mode_t)app_settings_get()->sysmon_mode;
    if (sm == SYSMON_MODE_OFF) {
        lv_label_set_text(s_footer_hint, s_footer_text);
        lv_obj_set_style_text_color(s_footer_hint, ui_text_dim_color(), 0);
        lv_obj_set_hidden(s_footer_hint, false);
    } else {
        lv_obj_set_hidden(s_footer_hint, true);
    }
}

static void exit_current_view(void) {
    if (s_fullscreen) {
        ui_shell_set_fullscreen(false);
    }
    if (s_mode == UI_MODE_HOME) {
        ui_home_exit();
    } else if (s_mode == UI_MODE_MENU) {
        ui_menu_exit();
    } else if (s_mode == UI_MODE_APP) {
        const ui_app_desc_t *app = ui_menu_get_app(s_active_app);
        if (app && app->exit) {
            app->exit();
        }
    }
    ui_shell_set_rec_indicator(false);
}

static void switch_view(ui_mode_t new_mode, int app_idx, int slide_dir) {
    exit_current_view();

    if (s_outgoing_view) {
        lv_anim_delete(s_outgoing_view, anim_x_cb);
        lv_obj_delete(s_outgoing_view);
        s_outgoing_view = NULL;
    }

    if (s_active_view) {
        lv_anim_delete(s_active_view, anim_x_cb);
        bool keep_outgoing = (slide_dir != 0);
#if LV_USE_STDLIB_MALLOC == LV_STDLIB_BUILTIN
        if (keep_outgoing) {
            lv_mem_monitor_t mon;
            lv_mem_monitor(&mon);
            if (mon.free_size < 32768U || mon.free_biggest_size < 16384U ||
                esp_get_free_heap_size() < 49152U) {
                keep_outgoing = false;
            }
        }
#else
        if (keep_outgoing && esp_get_free_heap_size() < 49152U) {
            keep_outgoing = false;
        }
#endif
        if (!keep_outgoing) {
            lv_obj_delete(s_active_view);
            s_active_view = NULL;
        } else {
            s_outgoing_view = s_active_view;
            s_active_view = NULL;
        }
    }

    s_mode = new_mode;
    s_active_app = (new_mode == UI_MODE_APP) ? app_idx : -1;
    s_custom_title[0] = '\0';
    s_status_cycle_sec = 0U;

    if (new_mode == UI_MODE_HOME) {
        snprintf(s_footer_text, sizeof(s_footer_text), "%s", i18n_str(STR_HINT_HOME));
    } else if (new_mode == UI_MODE_MENU) {
        snprintf(s_footer_text, sizeof(s_footer_text), "%s", i18n_str(STR_HINT_MENU));
    } else {
        snprintf(s_footer_text, sizeof(s_footer_text), "%s", i18n_str(STR_HINT_BACK));
    }

    lv_obj_t *new_view = lv_obj_create(s_viewport);
    lv_obj_remove_style_all(new_view);
    lv_obj_set_size(new_view, UI_SCREEN_W, UI_VIEWPORT_H);
    lv_obj_set_pos(new_view, 0, 0);
    lv_obj_set_scrollbar_mode(new_view, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(new_view, false);
    s_active_view = new_view;

    if (new_mode == UI_MODE_HOME) {
        ui_home_enter(new_view);
    } else if (new_mode == UI_MODE_MENU) {
        ui_menu_enter(new_view);
    } else {
        const ui_app_desc_t *app = ui_menu_get_app(app_idx);
        if (app && app->enter) {
            app->enter(new_view);
        }
    }

    refresh_status_bar();
    refresh_footer_visibility();

#if LV_USE_STDLIB_MALLOC == LV_STDLIB_BUILTIN
    {
        lv_mem_monitor_t mon;
        lv_mem_monitor(&mon);
        ESP_LOGI("ui_shell",
                 "view=%d app=%d lv_mem: total=%u free=%u max_used=%u used=%u%% frag=%u%% heap=%lu",
                 (int)new_mode, app_idx,
                 (unsigned)mon.total_size, (unsigned)mon.free_size,
                 (unsigned)mon.max_used, (unsigned)mon.used_pct,
                 (unsigned)mon.frag_pct, (unsigned long)esp_get_free_heap_size());
    }
#endif

    if (slide_dir != 0) {
        const int32_t enter_from = (slide_dir > 0) ? UI_SCREEN_W : -UI_SCREEN_W;
        const int32_t exit_to = (slide_dir > 0) ? -UI_SCREEN_W : UI_SCREEN_W;

        lv_obj_set_x(new_view, enter_from);
        lv_anim_t a_in;
        lv_anim_init(&a_in);
        lv_anim_set_var(&a_in, new_view);
        lv_anim_set_values(&a_in, enter_from, 0);
        lv_anim_set_duration(&a_in, VIEW_SLIDE_MS);
        lv_anim_set_path_cb(&a_in, lv_anim_path_ease_out);
        lv_anim_set_exec_cb(&a_in, anim_x_cb);
        lv_anim_start(&a_in);

        if (s_outgoing_view) {
            lv_anim_t a_out;
            lv_anim_init(&a_out);
            lv_anim_set_var(&a_out, s_outgoing_view);
            lv_anim_set_values(&a_out, 0, exit_to);
            lv_anim_set_duration(&a_out, VIEW_SLIDE_MS);
            lv_anim_set_path_cb(&a_out, lv_anim_path_ease_out);
            lv_anim_set_exec_cb(&a_out, anim_x_cb);
            lv_anim_set_completed_cb(&a_out, outgoing_anim_done_cb);
            lv_anim_start(&a_out);
        }
    }
}

void ui_shell_init(void) {
    s_root_scr = lv_obj_create(NULL);
    ui_style_screen(s_root_scr);

    s_status_bar = lv_obj_create(s_root_scr);
    lv_obj_remove_style_all(s_status_bar);
    lv_obj_set_size(s_status_bar, UI_SCREEN_W, UI_STATUS_H);
    lv_obj_set_pos(s_status_bar, 0, 0);
    lv_obj_set_style_bg_color(s_status_bar, ui_status_bg_color(), 0);
    lv_obj_set_style_bg_opa(s_status_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_status_bar, 1, 0);
    lv_obj_set_style_border_side(s_status_bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(s_status_bar, ui_border_color(), 0);
    lv_obj_set_scrollable(s_status_bar, false);

    s_status_dot = lv_obj_create(s_status_bar);
    lv_obj_remove_style_all(s_status_dot);
    lv_obj_set_size(s_status_dot, 5, 5);
    lv_obj_set_style_radius(s_status_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_status_dot, LV_OPA_COVER, 0);
    lv_obj_align(s_status_dot, LV_ALIGN_LEFT_MID, 18, 0);

    s_status_lbl = lv_label_create(s_status_bar);
    lv_label_set_text(s_status_lbl, "RELIQUARY");
    lv_obj_set_width(s_status_lbl, 104);
    lv_label_set_long_mode(s_status_lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(s_status_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_status_lbl, LV_ALIGN_LEFT_MID, 27, 0);

    s_status_right = lv_obj_create(s_status_bar);
    lv_obj_remove_style_all(s_status_right);
    lv_obj_set_size(s_status_right, LV_SIZE_CONTENT, 22);
    lv_obj_set_flex_flow(s_status_right, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_status_right, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(s_status_right, 5, 0);
    lv_obj_align(s_status_right, LV_ALIGN_RIGHT_MID, -16, 0);
    lv_obj_set_scrollable(s_status_right, false);

    s_rec_pill = lv_obj_create(s_status_right);
    lv_obj_remove_style_all(s_rec_pill);
    lv_obj_set_size(s_rec_pill, 30, 15);
    lv_obj_set_style_radius(s_rec_pill, 7, 0);
    lv_obj_set_style_bg_opa(s_rec_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_rec_pill, 1, 0);
    lv_obj_set_scrollable(s_rec_pill, false);
    lv_obj_set_hidden(s_rec_pill, true);

    s_rec_lbl = lv_label_create(s_rec_pill);
    lv_label_set_text(s_rec_lbl, "REC");
    lv_obj_set_style_text_font(s_rec_lbl, &lv_font_montserrat_10, 0);
    lv_obj_center(s_rec_lbl);

    s_bt_icon_lbl = lv_label_create(s_status_right);
    lv_label_set_text(s_bt_icon_lbl, LV_SYMBOL_BLUETOOTH);
    lv_obj_set_style_text_font(s_bt_icon_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_hidden(s_bt_icon_lbl, true);

    s_wifi_icon_lbl = lv_label_create(s_status_right);
    lv_label_set_text(s_wifi_icon_lbl, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(s_wifi_icon_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_hidden(s_wifi_icon_lbl, true);

    lv_obj_t *bat_box = lv_obj_create(s_status_right);
    lv_obj_remove_style_all(bat_box);
    lv_obj_set_size(bat_box, LV_SIZE_CONTENT, 20);
    lv_obj_set_flex_flow(bat_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bat_box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(bat_box, 2, 0);
    lv_obj_set_scrollable(bat_box, false);

    s_bat_icon_lbl = lv_label_create(bat_box);
    lv_label_set_text(s_bat_icon_lbl, LV_SYMBOL_BATTERY_EMPTY);
    lv_obj_set_style_text_font(s_bat_icon_lbl, &lv_font_montserrat_14, 0);

    s_bat_pct_lbl = lv_label_create(bat_box);
    lv_label_set_text(s_bat_pct_lbl, "--");
    lv_obj_set_style_text_font(s_bat_pct_lbl, &font_sarasa_14, 0);

    s_viewport = lv_obj_create(s_root_scr);
    lv_obj_remove_style_all(s_viewport);
    lv_obj_set_size(s_viewport, UI_SCREEN_W, UI_VIEWPORT_H);
    lv_obj_set_pos(s_viewport, 0, UI_VIEWPORT_Y);
    lv_obj_set_scrollbar_mode(s_viewport, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(s_viewport, false);

    s_footer_hint = lv_label_create(s_root_scr);
    lv_label_set_text(s_footer_hint, "");
    lv_obj_set_style_text_font(s_footer_hint, &font_sarasa_14, 0);
    lv_obj_align(s_footer_hint, LV_ALIGN_TOP_MID, 0, UI_FOOTER_Y + 6);

    lv_obj_t *old_scr = lv_screen_active();
    lv_screen_load(s_root_scr);
    if (old_scr && old_scr != s_root_scr) {
        lv_obj_delete(old_scr);
    }

    s_last_status_str[0] = '\0';
    s_last_bat_soc = -2;
    s_last_bat_state = -1;
    s_last_wifi_state = -1;
    s_last_bt_state = -1;
    s_fullscreen = false;
    switch_view(UI_MODE_HOME, -1, 0);
    ui_shell_apply_theme();
}

void ui_shell_open_menu(void) {
    if (s_mode == UI_MODE_MENU) return;
    switch_view(UI_MODE_MENU, -1, 1);
}

void ui_shell_open_app(int app_idx) {
    const int count = ui_menu_app_count();
    if (app_idx < 0 || app_idx >= count) return;
    switch_view(UI_MODE_APP, app_idx, 1);
}

void ui_shell_go_back(void) {
    if (s_mode == UI_MODE_APP) {
        switch_view(UI_MODE_MENU, -1, -1);
    } else if (s_mode == UI_MODE_MENU) {
        switch_view(UI_MODE_HOME, -1, -1);
    }
}

void ui_shell_reload_view(void) {
    if (!s_root_scr) return;
    switch_view(s_mode, s_active_app, 0);
}

void ui_shell_set_status_title(const char *text) {
    if (text) {
        snprintf(s_custom_title, sizeof(s_custom_title), "%s", text);
    } else {
        s_custom_title[0] = '\0';
    }
    s_status_cycle_sec = 0U;
    refresh_status_bar();
}

void ui_shell_refresh_status(void) {
    refresh_status_bar();
}

void ui_shell_set_footer_hint(const char *text) {
    snprintf(s_footer_text, sizeof(s_footer_text), "%s", text ? text : "");
    refresh_footer_visibility();
}

void ui_shell_set_rec_indicator(bool active) {
    s_rec_active = active;
    if (!s_rec_pill) return;
    lv_obj_set_hidden(s_rec_pill, !active);
}

void ui_shell_set_fullscreen(bool enabled) {
    if (s_fullscreen == enabled) return;
    s_fullscreen = enabled;
    if (!s_root_scr || !s_viewport) return;

    if (enabled) {
        if (s_status_bar) lv_obj_set_hidden(s_status_bar, true);
        if (s_footer_hint) lv_obj_set_hidden(s_footer_hint, true);
#if LV_USE_SYSMON
        lv_display_t *disp = lv_display_get_default();
        if (disp) {
#if LV_USE_PERF_MONITOR
            lv_sysmon_hide_performance(disp);
#endif
#if LV_USE_MEM_MONITOR
            lv_sysmon_hide_memory(disp);
#endif
        }
#endif
        lv_obj_set_pos(s_viewport, 0, 0);
        lv_obj_set_size(s_viewport, UI_SCREEN_W, UI_SCREEN_H);
        if (s_active_view) {
            lv_obj_set_size(s_active_view, UI_SCREEN_W, UI_SCREEN_H);
        }
    } else {
        if (s_status_bar) lv_obj_set_hidden(s_status_bar, false);
        lv_obj_set_pos(s_viewport, 0, UI_VIEWPORT_Y);
        lv_obj_set_size(s_viewport, UI_SCREEN_W, UI_VIEWPORT_H);
        if (s_active_view) {
            lv_obj_set_size(s_active_view, UI_SCREEN_W, UI_VIEWPORT_H);
        }
        s_last_status_str[0] = '\0';
        s_last_wifi_state = -1;
        s_last_bt_state = -1;
        refresh_status_bar();
        ui_shell_apply_sysmon();
    }
}

bool ui_shell_is_fullscreen(void) {
    return s_fullscreen;
}

void ui_shell_apply_theme(void) {
    if (s_root_scr) {
        ui_style_screen(s_root_scr);
    }
    if (s_status_bar) {
        lv_obj_set_style_bg_color(s_status_bar, ui_status_bg_color(), 0);
        lv_obj_set_style_border_color(s_status_bar, ui_border_color(), 0);
    }
    const lv_color_t accent = ui_accent_color();
    if (s_status_dot) {
        lv_obj_set_style_bg_color(s_status_dot, accent, 0);
    }
    if (s_status_lbl) {
        lv_obj_set_style_text_color(s_status_lbl, accent, 0);
    }
    if (s_rec_pill && s_rec_lbl) {
        lv_obj_set_style_bg_color(s_rec_pill,
                                  lv_color_hex(ui_is_dark() ? 0x45121B : 0xFEE2E2), 0);
        lv_obj_set_style_border_color(s_rec_pill, ui_red_color(), 0);
        lv_obj_set_style_text_color(s_rec_lbl, ui_red_color(), 0);
    }
    s_last_status_str[0] = '\0';
    s_last_bat_soc = -2;
    s_last_bat_state = -1;
    s_last_wifi_state = -1;
    s_last_bt_state = -1;
    ui_shell_reload_view();
    ui_shell_apply_sysmon();
}

static void style_sysmon_label(lv_obj_t *lbl, lv_color_t text_color) {
    if (!lbl) return;
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_10, 0);
    lv_obj_set_style_text_color(lbl, text_color, 0);
    lv_obj_set_style_bg_color(lbl, lv_color_hex(ui_is_dark() ? 0x0B101B : 0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(lbl, LV_OPA_80, 0);
    lv_obj_set_style_radius(lbl, 6, 0);
    lv_obj_set_style_border_width(lbl, 1, 0);
    lv_obj_set_style_border_color(lbl, ui_border_color(), 0);
    lv_obj_set_style_pad_ver(lbl, 2, 0);
    lv_obj_set_style_pad_hor(lbl, 5, 0);
}

void ui_shell_apply_sysmon(void) {
#if LV_USE_SYSMON
    lv_display_t *disp = lv_display_get_default();
    if (!disp) {
        refresh_footer_visibility();
        return;
    }

    const sysmon_mode_t mode = (sysmon_mode_t)app_settings_get()->sysmon_mode;
#if LV_USE_PERF_MONITOR
    if (mode == SYSMON_MODE_OFF) {
        lv_sysmon_hide_performance(disp);
    } else {
        lv_sysmon_show_performance(disp);
    }
#endif
#if LV_USE_MEM_MONITOR
    if (mode == SYSMON_MODE_BOTH) {
        lv_sysmon_show_memory(disp);
    } else {
        lv_sysmon_hide_memory(disp);
    }
#endif

    lv_obj_t *sys_layer = lv_display_get_layer_sys(disp);
    if (sys_layer) {
        lv_obj_t *perf_lbl = lv_obj_get_child(sys_layer, 0);
        lv_obj_t *mem_lbl = lv_obj_get_child(sys_layer, 1);

        if (perf_lbl) {
            style_sysmon_label(perf_lbl, ui_accent_color());
            if (mode == SYSMON_MODE_BOTH) {
                lv_obj_align(perf_lbl, LV_ALIGN_BOTTOM_MID, -46, -6);
            } else if (mode == SYSMON_MODE_PERF) {
                lv_obj_align(perf_lbl, LV_ALIGN_BOTTOM_MID, 0, -6);
            }
        }
        if (mem_lbl) {
            style_sysmon_label(mem_lbl, ui_text_body_color());
            if (mode == SYSMON_MODE_BOTH) {
                lv_obj_align(mem_lbl, LV_ALIGN_BOTTOM_MID, 48, -6);
            }
        }
    }
#endif
    refresh_footer_visibility();
}

void ui_shell_handle_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    s_idle_sec = 0;

    if (s_is_dimmed) {
        s_is_dimmed = false;
        bsp_display_backlight(app_settings_get()->backlight_pct);
        if (ev == BSP_BTN_PRESS) {
            s_wake_swallow = true;
        }
        return;
    }

    if (s_wake_swallow) {
        if (ev == BSP_BTN_RELEASE) {
            s_wake_swallow = false;
        }
        return;
    }

    if (s_mode == UI_MODE_HOME) {
        ui_home_on_key(btn, ev, mv);
        return;
    }

    if (btn == BSP_BTN_OK && ev == BSP_BTN_LONG) {
        if (s_mode == UI_MODE_APP) {
            const ui_app_desc_t *app = ui_menu_get_app(s_active_app);
            if (app && app->on_back && app->on_back()) {
                return;
            }
        }
        ui_shell_go_back();
        return;
    }

    if (s_mode == UI_MODE_MENU) {
        ui_menu_on_key(btn, ev, mv);
    } else if (s_mode == UI_MODE_APP) {
        const ui_app_desc_t *app = ui_menu_get_app(s_active_app);
        if (app && app->on_key) {
            app->on_key(btn, ev, mv);
        }
    }
}

void ui_shell_tick_1s(void) {
    const uint32_t dim_sec = app_settings_auto_dim_sec();
    if (dim_sec > 0 && !s_is_dimmed && !s_rec_active) {
        s_idle_sec++;
        if (s_idle_sec >= dim_sec) {
            s_is_dimmed = true;
            bsp_display_backlight(8);
        }
    } else if (s_rec_active) {
        s_idle_sec = 0;
    }

    rtc_clock_tick_1s();
    pet_storage_tick_1s();
    net_service_poll_1s();
    s_status_cycle_sec++;
    refresh_status_bar();

    if (s_mode == UI_MODE_HOME) {
        ui_home_on_tick();
    } else if (s_mode == UI_MODE_MENU) {
        ui_menu_on_tick();
    } else if (s_mode == UI_MODE_APP) {
        const ui_app_desc_t *app = ui_menu_get_app(s_active_app);
        if (app && app->on_tick) {
            app->on_tick();
        }
    }
}
