#include "ui_app.h"
#include "ui_theme.h"
#include "app_settings.h"
#include "battery_service.h"
#include "bsp_display.h"
#include "character_pack.h"
#include "i18n.h"
#include "pet_core.h"
#include "pet_storage.h"
#include "profile_store.h"
#include "rtc_clock.h"
#include "time_fmt.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

#define HOME_PAGE_COUNT 4

static const int16_t SIN_Q10[16] = {
    0, 107, 213, 316, 416, 512, 602, 685,
    761, 828, 887, 935, 974, 1002, 1018, 1024
};

static int s_page = 0;

static lv_obj_t *s_pager;
static lv_obj_t *s_dots[HOME_PAGE_COUNT];

/* Page 0: Clockface (4 themes) */
static lv_obj_t *s_hour_lbl;
static lv_obj_t *s_colon_lbl;
static lv_obj_t *s_min_lbl;
static lv_obj_t *s_big_hm_lbl;
static lv_obj_t *s_sec_lbl;
static lv_obj_t *s_date_lbl;
static lv_obj_t *s_sec_fill;
static lv_obj_t *s_glance_lbl;
static lv_obj_t *s_apps_cue_lbl;

/* Analog clock lines */
static lv_obj_t *s_hand_hour;
static lv_obj_t *s_hand_min;
static lv_obj_t *s_hand_sec;
static lv_point_precise_t s_tick_pts[12][2];
static lv_point_precise_t s_hour_pts[2];
static lv_point_precise_t s_min_pts[2];
static lv_point_precise_t s_sec_pts[2];

/* Orbital clock arcs */
static lv_obj_t *s_orb_sec_arc;
static lv_obj_t *s_orb_min_arc;

/* Page 1: Desk Calendar Widget */
static lv_obj_t *s_cal_day_num;
static lv_obj_t *s_cal_wday_lbl;
static lv_obj_t *s_cal_mon_lbl;
static lv_obj_t *s_cal_week_pills[7];
static lv_obj_t *s_cal_week_nums[7];
static lv_obj_t *s_cal_prog_lbl;
static lv_obj_t *s_cal_prog_fill;

/* Page 2: Personal Card, Mood & Companion Pet Status */
static lv_obj_t *s_p2_name_lbl;
static lv_obj_t *s_p2_mood_pill;
static lv_obj_t *s_p2_mood_lbl;
static lv_obj_t *s_p2_title_lbl;
static lv_obj_t *s_p2_sub_lbl;
static lv_obj_t *s_p2_extra_lbl;
static lv_obj_t *s_p2_pet_name_lbl;
static lv_obj_t *s_p2_pet_state_lbl;
static lv_obj_t *s_p2_pet_trust_lbl;
static lv_obj_t *s_p2_stat_bars[4];
static lv_obj_t *s_p2_stat_vals[4];
static int32_t s_p2_bar_w = 80;

/* Page 3: Power & Audio Glance Widget */
static lv_obj_t *s_bat_arc;
static lv_obj_t *s_bat_big_lbl;
static lv_obj_t *s_bat_mv_lbl;
static lv_obj_t *s_bat_chip_lbl;
static lv_obj_t *s_bat_mm_lbl;
static lv_obj_t *s_aud_state_lbl;
static lv_obj_t *s_aud_vol_lbl;

static int s_mv_min = -1;
static int s_mv_max = -1;

static int32_t s_last_hm_key = -1;
static int s_last_mday = -1;
static int s_last_cal_yday = -1;
static char s_last_glance[40];

static void anim_h_cb(void *obj, int32_t h) {
    lv_obj_set_height((lv_obj_t *)obj, h);
}

static void anim_w_cb(void *obj, int32_t w) {
    lv_obj_set_width((lv_obj_t *)obj, w);
}

static void step60_vec(int step, int32_t r, int32_t *dx, int32_t *dy) {
    int s = ((step % 60) + 60) % 60;
    int32_t sv = 0;
    int32_t cv = 0;
    if (s <= 15) {
        sv = SIN_Q10[s];
        cv = SIN_Q10[15 - s];
    } else if (s <= 30) {
        sv = SIN_Q10[30 - s];
        cv = -SIN_Q10[s - 15];
    } else if (s <= 45) {
        sv = -SIN_Q10[s - 30];
        cv = -SIN_Q10[45 - s];
    } else {
        sv = -SIN_Q10[60 - s];
        cv = SIN_Q10[s - 45];
    }
    *dx = (r * sv) / 1024;
    *dy = -(r * cv) / 1024;
}

static void update_page_dots(bool animate) {
    const lv_color_t accent = ui_accent_color();
    const lv_color_t dim = ui_border_color();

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

static void refresh_page0_clock(const struct tm *t) {
    const app_settings_t *cfg = app_settings_get();
    const uint8_t theme = cfg->clock_theme;
    const bool use_24h = (cfg->time_24h != 0U);
    const int w = (t->tm_wday >= 0 && t->tm_wday < 7) ? t->tm_wday : 0;
    const int m = (t->tm_mon >= 0 && t->tm_mon < 12) ? t->tm_mon : 0;

    int disp_h = 0;
    const char *ampm = "";
    time_fmt_parts(t->tm_hour, use_24h, &disp_h, &ampm);

    const int32_t hm_key = (t->tm_hour << 8) | t->tm_min |
                           (use_24h ? (1 << 16) : 0) | ((int32_t)theme << 17);
    const bool hm_changed = (hm_key != s_last_hm_key);
    const bool mday_changed = (t->tm_mday != s_last_mday);

    if (hm_changed) {
        s_last_hm_key = hm_key;
        if (s_hour_lbl) lv_label_set_text_fmt(s_hour_lbl, "%02d", disp_h);
        if (s_min_lbl) lv_label_set_text_fmt(s_min_lbl, "%02d", t->tm_min);
        if (s_big_hm_lbl) {
            lv_label_set_text_fmt(s_big_hm_lbl, "%02d:%02d", disp_h, t->tm_min);
        }
        if (s_hand_hour && s_hand_min) {
            const int32_t cx = 80;
            const int32_t cy = 80;
            const int h_step = ((t->tm_hour % 12) * 5) + (t->tm_min / 12);
            int32_t dx = 0, dy = 0;

            step60_vec(h_step, 38, &dx, &dy);
            s_hour_pts[0].x = cx;
            s_hour_pts[0].y = cy;
            s_hour_pts[1].x = cx + dx;
            s_hour_pts[1].y = cy + dy;
            lv_line_set_points(s_hand_hour, s_hour_pts, 2);

            step60_vec(t->tm_min, 56, &dx, &dy);
            s_min_pts[0].x = cx;
            s_min_pts[0].y = cy;
            s_min_pts[1].x = cx + dx;
            s_min_pts[1].y = cy + dy;
            lv_line_set_points(s_hand_min, s_min_pts, 2);
        }
        if (s_orb_min_arc) {
            lv_arc_set_value(s_orb_min_arc, (int32_t)(t->tm_min * 100 / 59));
        }
        if (s_date_lbl && theme == 2U) {
            char tbuf[16];
            time_fmt_hm(t->tm_hour, t->tm_min, use_24h, tbuf, sizeof(tbuf));
            lv_label_set_text_fmt(s_date_lbl, "%s · %s", i18n_wday_short(w), tbuf);
        }
    }

    if (mday_changed) {
        s_last_mday = t->tm_mday;
        if (s_date_lbl && theme != 2U) {
            lv_label_set_text_fmt(s_date_lbl, "%s · %s %02d · %04d",
                                  i18n_wday_short(w), i18n_month_short(m),
                                  t->tm_mday, t->tm_year + 1900);
        }
    }

    if (s_colon_lbl) {
        lv_obj_set_style_text_color(
            s_colon_lbl,
            (t->tm_sec & 1) ? ui_text_dim_color() : ui_text_color(), 0);
    }
    if (s_sec_lbl) {
        if (use_24h) {
            lv_label_set_text_fmt(s_sec_lbl, ":%02d", t->tm_sec);
        } else {
            lv_label_set_text_fmt(s_sec_lbl, ":%02d %s", t->tm_sec, ampm);
        }
        lv_obj_set_style_text_color(s_sec_lbl, ui_accent_color(), 0);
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
        char gbuf[40];
        snprintf(gbuf, sizeof(gbuf), "%s %u%% · %s %u%% · %s",
                 i18n_str(STR_HOME_BL), (unsigned)cfg->backlight_pct,
                 i18n_str(STR_HOME_VOL), (unsigned)cfg->volume_pct,
                 use_24h ? "24h" : "12h");
        if (strcmp(gbuf, s_last_glance) != 0) {
            snprintf(s_last_glance, sizeof(s_last_glance), "%s", gbuf);
            lv_label_set_text(s_glance_lbl, gbuf);
        }
    }
    if (s_apps_cue_lbl && hm_changed) {
        lv_label_set_text(s_apps_cue_lbl, i18n_str(STR_HOME_OPEN_APPS));
        lv_obj_set_style_text_color(s_apps_cue_lbl, ui_accent_color(), 0);
    }

    if (s_hand_sec) {
        const int32_t cx = 80;
        const int32_t cy = 80;
        int32_t dx = 0, dy = 0;
        step60_vec(t->tm_sec, 62, &dx, &dy);
        s_sec_pts[0].x = cx - (dx / 5);
        s_sec_pts[0].y = cy - (dy / 5);
        s_sec_pts[1].x = cx + dx;
        s_sec_pts[1].y = cy + dy;
        lv_line_set_points(s_hand_sec, s_sec_pts, 2);
    }

    if (s_orb_sec_arc) {
        lv_arc_set_value(s_orb_sec_arc, (int32_t)(t->tm_sec * 100 / 59));
    }
}

static void refresh_page1_calendar(const struct tm *t) {
    if (t->tm_yday == s_last_cal_yday) return;
    s_last_cal_yday = t->tm_yday;
    const int year = t->tm_year + 1900;
    const int mon = t->tm_mon + 1;
    const int days_in_mon = rtc_days_in_month(year, mon);

    if (s_cal_day_num) {
        lv_label_set_text_fmt(s_cal_day_num, "%02d", t->tm_mday);
    }
    if (s_cal_wday_lbl) {
        const int w = (t->tm_wday >= 0 && t->tm_wday < 7) ? t->tm_wday : 0;
        lv_label_set_text(s_cal_wday_lbl, i18n_wday_full(w));
        lv_obj_set_style_text_color(s_cal_wday_lbl, ui_accent_color(), 0);
    }
    if (s_cal_mon_lbl) {
        const int m = (t->tm_mon >= 0 && t->tm_mon < 12) ? t->tm_mon : 0;
        lv_label_set_text_fmt(s_cal_mon_lbl, "%s %04d", i18n_month_full(m), year);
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
                is_today ? accent : ui_text_body_color(), 0);
        }
        if (s_cal_week_pills[i]) {
            lv_obj_set_style_bg_color(s_cal_week_pills[i], is_today ? tint : ui_card_color(), 0);
            lv_obj_set_style_bg_opa(s_cal_week_pills[i], is_today ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(s_cal_week_pills[i], is_today ? 1 : 0, 0);
            lv_obj_set_style_border_color(s_cal_week_pills[i], accent, 0);
        }
    }

    const int pct = (t->tm_mday * 100) / days_in_mon;
    if (s_cal_prog_lbl) {
        char buf[32];
        snprintf(buf, sizeof(buf), i18n_str(STR_HOME_MONTH_DAY), t->tm_mday, days_in_mon);
        lv_label_set_text_fmt(s_cal_prog_lbl, "%s · %d%%", buf, pct);
    }
    if (s_cal_prog_fill) {
        lv_obj_set_width(s_cal_prog_fill, (184 * pct) / 100);
        lv_obj_set_style_bg_color(s_cal_prog_fill, accent, 0);
    }
}

static uint32_t p2_mood_tint(uint32_t hex) {
    const uint32_t r = (hex >> 16) & 0xFFU;
    const uint32_t g = (hex >> 8) & 0xFFU;
    const uint32_t b = hex & 0xFFU;
    if (ui_is_dark()) {
        return (((r / 5U) + 12U) << 16) | (((g / 5U) + 16U) << 8) | ((b / 5U) + 26U);
    }
    return (((r + 255U * 4U) / 5U) << 16) |
           (((g + 255U * 4U) / 5U) << 8) |
           ((b + 255U * 4U) / 5U);
}

static const char *p2_pet_anim_str(pet_anim_t anim) {
    static const str_id_t ids[PET_ANIM_COUNT] = {
        STR_PETS_RELAX, STR_PETS_INTERACT, STR_PETS_MOVE, STR_PETS_SIT, STR_PETS_SLEEP,
    };
    return i18n_str(ids[anim < PET_ANIM_COUNT ? anim : 0]);
}

static void refresh_page2_personal_pet(void) {
    user_profile_t prof;
    profile_store_copy(&prof);
    const mood_preset_t *mp = profile_mood_preset(prof.mood_id);
    const lv_color_t mcol = lv_color_hex(mp->color_hex);
    const lv_color_t mbg = lv_color_hex(p2_mood_tint(mp->color_hex));
    const lv_color_t accent = ui_accent_color();

    if (s_p2_name_lbl) {
        lv_label_set_text(s_p2_name_lbl, prof.name);
    }
    if (s_p2_mood_pill) {
        lv_obj_set_style_bg_color(s_p2_mood_pill, mbg, 0);
        lv_obj_set_style_border_color(s_p2_mood_pill, mcol, 0);
    }
    if (s_p2_mood_lbl) {
        lv_label_set_text_fmt(s_p2_mood_lbl, "%s %s", mp->icon, i18n_str(mp->name_id));
        lv_obj_set_style_text_color(s_p2_mood_lbl, mcol, 0);
    }
    if (s_p2_title_lbl) {
        lv_label_set_text(s_p2_title_lbl, prof.title[0] ? prof.title : "--");
    }
    if (s_p2_sub_lbl) {
        const char *sub = i18n_str(mp->tag_id);
        if (prof.show_contact && prof.contact[0]) {
            sub = prof.contact;
        } else if (prof.mood_note[0]) {
            sub = prof.mood_note;
        }
        lv_label_set_text(s_p2_sub_lbl, sub);
    }
    if (s_p2_extra_lbl) {
        if (prof.show_contact) {
            const char *note = prof.mood_note[0] ? prof.mood_note : i18n_str(mp->tag_id);
            lv_label_set_text(s_p2_extra_lbl, note);
        } else {
            lv_label_set_text(s_p2_extra_lbl, prof.contact[0] ? prof.contact : "--");
        }
    }

    const character_pack_t *ch = character_active();
    const pet_state_t *pet = pet_storage_state();
    if (s_p2_pet_name_lbl) {
        lv_label_set_text(s_p2_pet_name_lbl, i18n_str(ch->name_id));
    }
    if (s_p2_pet_trust_lbl && pet) {
        const unsigned t_pct = (unsigned)((pet->trust * 100U) / 200U);
        lv_label_set_text_fmt(s_p2_pet_trust_lbl, i18n_str(STR_HOME3_PET_TRUST), t_pct);
        lv_obj_set_style_text_color(s_p2_pet_trust_lbl, accent, 0);
    }
    if (s_p2_pet_state_lbl && pet) {
        lv_label_set_text_fmt(s_p2_pet_state_lbl, "%s · %lu",
                              pet->sleeping ? i18n_str(STR_PETS_SLEEP) : p2_pet_anim_str(pet->cur_anim),
                              (unsigned long)pet->total_pats);
    }

    if (pet) {
        const uint8_t vals[4] = { pet->hunger, pet->thirst, pet->mood, pet->energy };
        const lv_color_t cols[4] = {
            ui_green_color(), ui_blue_color(), lv_color_hex(0xF472B6), accent
        };
        for (int i = 0; i < 4; i++) {
            if (s_p2_stat_bars[i]) {
                int32_t w = ((int32_t)vals[i] * s_p2_bar_w) / 100;
                if (w < 2 && vals[i] > 0U) w = 2;
                lv_obj_set_width(s_p2_stat_bars[i], w);
                lv_color_t c = cols[i];
                if (vals[i] < 20U) c = ui_red_color();
                else if (vals[i] < 40U) c = ui_amber_color();
                lv_obj_set_style_bg_color(s_p2_stat_bars[i], c, 0);
            }
            if (s_p2_stat_vals[i]) {
                lv_label_set_text_fmt(s_p2_stat_vals[i], "%u%%", (unsigned)vals[i]);
            }
        }
    }
}

static void refresh_page3_power_audio(const battery_snapshot_t *bat) {
    if (bat->mv >= 0) {
        if (s_mv_min < 0 || bat->mv < s_mv_min) s_mv_min = bat->mv;
        if (s_mv_max < 0 || bat->mv > s_mv_max) s_mv_max = bat->mv;
    }

    lv_color_t col = ui_text_dim_color();
    int32_t soc = 0;
    if (bat->state == BATTERY_STATE_READY && bat->soc >= 0) {
        soc = bat->soc > 100 ? 100 : bat->soc;
        col = ui_green_color();
        if (soc <= 15) col = ui_red_color();
        else if (soc <= 30) col = ui_amber_color();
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
        if (bat->state == BATTERY_STATE_INIT) {
            lv_label_set_text_fmt(s_bat_chip_lbl, "CW %s", i18n_str(STR_HOME_INIT));
        } else if (bat->state == BATTERY_STATE_NOT_FOUND) {
            lv_label_set_text_fmt(s_bat_chip_lbl, "CW %s", i18n_str(STR_HOME_NA));
        } else {
            lv_label_set_text_fmt(s_bat_chip_lbl, "CW %s", i18n_str(STR_HOME_READY));
        }
    }
    if (s_bat_mm_lbl) {
        if (s_mv_min >= 0 && s_mv_max >= 0) {
            lv_label_set_text_fmt(s_bat_mm_lbl, "%d-%d", s_mv_min, s_mv_max);
        } else {
            lv_label_set_text(s_bat_mm_lbl, "-- / --");
        }
    }
    if (s_aud_state_lbl) {
        lv_label_set_text_fmt(s_aud_state_lbl, "ES %s",
                              ui_is_audio_ready() ? i18n_str(STR_HOME_READY) : i18n_str(STR_HOME_NA));
        lv_obj_set_style_text_color(
            s_aud_state_lbl,
            ui_is_audio_ready() ? ui_accent_color() : ui_red_color(), 0);
    }
    if (s_aud_vol_lbl) {
        lv_label_set_text_fmt(s_aud_vol_lbl, "%s %u%%",
                              i18n_str(STR_HOME_VOL),
                              (unsigned)app_settings_get()->volume_pct);
    }
}

static void refresh_page(int page) {
    struct tm t;
    battery_snapshot_t bat;
    switch (page) {
    case 0:
        rtc_clock_get(&t);
        refresh_page0_clock(&t);
        break;
    case 1:
        rtc_clock_get(&t);
        refresh_page1_calendar(&t);
        break;
    case 2:
        refresh_page2_personal_pet();
        break;
    case 3:
        battery_service_get(&bat);
        refresh_page3_power_audio(&bat);
        break;
    default:
        break;
    }
}

static void refresh_all_pages(void) {
    struct tm t;
    rtc_clock_get(&t);
    battery_snapshot_t bat;
    battery_service_get(&bat);

    refresh_page0_clock(&t);
    refresh_page1_calendar(&t);
    refresh_page2_personal_pet();
    refresh_page3_power_audio(&bat);
}

static lv_obj_t *make_subpage(lv_obj_t *pager) {
    lv_obj_t *p = lv_obj_create(pager);
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, UI_SCREEN_W, UI_VIEWPORT_H);
    lv_obj_set_scrollable(p, false);
    return p;
}

static void build_clock_minimal(lv_obj_t *p) {
    lv_obj_t *row = lv_obj_create(p);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 18);

    s_hour_lbl = lv_label_create(row);
    lv_obj_set_style_text_font(s_hour_lbl, &font_sarasa_48, 0);
    lv_obj_set_style_text_color(s_hour_lbl, ui_text_color(), 0);

    s_colon_lbl = lv_label_create(row);
    lv_label_set_text(s_colon_lbl, ":");
    lv_obj_set_style_text_font(s_colon_lbl, &font_sarasa_48, 0);

    s_min_lbl = lv_label_create(row);
    lv_obj_set_style_text_font(s_min_lbl, &font_sarasa_48, 0);
    lv_obj_set_style_text_color(s_min_lbl, ui_text_color(), 0);

    s_sec_lbl = lv_label_create(p);
    lv_obj_set_style_text_font(s_sec_lbl, &font_sarasa_18, 0);
    lv_obj_align(s_sec_lbl, LV_ALIGN_TOP_MID, 0, 76);

    lv_obj_t *date_pill = ui_create_card(p, 194, 28, 14, 0);
    lv_obj_align(date_pill, LV_ALIGN_TOP_MID, 0, 106);
    s_date_lbl = lv_label_create(date_pill);
    lv_obj_set_style_text_font(s_date_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_date_lbl, ui_text_body_color(), 0);
    lv_obj_center(s_date_lbl);

    lv_obj_t *sec_track = lv_obj_create(p);
    lv_obj_remove_style_all(sec_track);
    lv_obj_set_size(sec_track, 184, 5);
    lv_obj_set_style_radius(sec_track, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(sec_track, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(sec_track, LV_OPA_COVER, 0);
    lv_obj_align(sec_track, LV_ALIGN_TOP_MID, 0, 146);

    s_sec_fill = lv_obj_create(sec_track);
    lv_obj_remove_style_all(s_sec_fill);
    lv_obj_set_size(s_sec_fill, 0, 5);
    lv_obj_set_style_radius(s_sec_fill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_sec_fill, LV_OPA_COVER, 0);

    lv_obj_t *glance = ui_create_card(p, 206, 60, 12, 10);
    lv_obj_align(glance, LV_ALIGN_TOP_MID, 0, 166);

    s_glance_lbl = lv_label_create(glance);
    lv_obj_set_style_text_font(s_glance_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_glance_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_glance_lbl, LV_ALIGN_TOP_LEFT, 2, 0);

    s_apps_cue_lbl = lv_label_create(glance);
    lv_obj_set_style_text_font(s_apps_cue_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_apps_cue_lbl, LV_ALIGN_BOTTOM_LEFT, 2, 0);
}

static void build_clock_big_digital(lv_obj_t *p) {
    s_big_hm_lbl = lv_label_create(p);
    lv_obj_set_style_text_font(s_big_hm_lbl, &font_sarasa_64, 0);
    lv_obj_set_style_text_color(s_big_hm_lbl, ui_text_color(), 0);
    lv_obj_align(s_big_hm_lbl, LV_ALIGN_TOP_MID, 0, 28);

    lv_obj_t *sec_pill = ui_create_card(p, 96, 28, 14, 0);
    lv_obj_set_style_bg_color(sec_pill, ui_accent_tint_color(), 0);
    lv_obj_set_style_border_color(sec_pill, ui_accent_color(), 0);
    lv_obj_align(sec_pill, LV_ALIGN_TOP_MID, 0, 108);

    s_sec_lbl = lv_label_create(sec_pill);
    lv_obj_set_style_text_font(s_sec_lbl, &font_sarasa_18, 0);
    lv_obj_center(s_sec_lbl);

    s_date_lbl = lv_label_create(p);
    lv_obj_set_style_text_font(s_date_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_date_lbl, ui_text_body_color(), 0);
    lv_obj_align(s_date_lbl, LV_ALIGN_TOP_MID, 0, 148);

    lv_obj_t *sec_track = lv_obj_create(p);
    lv_obj_remove_style_all(sec_track);
    lv_obj_set_size(sec_track, 184, 6);
    lv_obj_set_style_radius(sec_track, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(sec_track, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(sec_track, LV_OPA_COVER, 0);
    lv_obj_align(sec_track, LV_ALIGN_TOP_MID, 0, 176);

    s_sec_fill = lv_obj_create(sec_track);
    lv_obj_remove_style_all(s_sec_fill);
    lv_obj_set_size(s_sec_fill, 0, 6);
    lv_obj_set_style_radius(s_sec_fill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_sec_fill, LV_OPA_COVER, 0);

    s_apps_cue_lbl = lv_label_create(p);
    lv_obj_set_style_text_font(s_apps_cue_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_apps_cue_lbl, LV_ALIGN_BOTTOM_MID, 0, -16);
}

static void build_clock_analog(lv_obj_t *p) {
    lv_obj_t *dial = lv_obj_create(p);
    lv_obj_remove_style_all(dial);
    lv_obj_set_size(dial, 162, 162);
    lv_obj_set_style_radius(dial, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dial, ui_card_color(), 0);
    lv_obj_set_style_bg_opa(dial, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(dial, 2, 0);
    lv_obj_set_style_border_color(dial, ui_border_color(), 0);
    lv_obj_align(dial, LV_ALIGN_TOP_MID, 0, 12);
    lv_obj_set_scrollable(dial, false);

    const int32_t cx = 80;
    const int32_t cy = 80;
    const lv_color_t accent = ui_accent_color();
    const lv_color_t tick_dim = ui_text_dim_color();

    for (int i = 0; i < 12; i++) {
        const bool major = (i % 3 == 0);
        int32_t dx1 = 0, dy1 = 0, dx2 = 0, dy2 = 0;
        step60_vec(i * 5, major ? 65 : 69, &dx1, &dy1);
        step60_vec(i * 5, 75, &dx2, &dy2);
        s_tick_pts[i][0].x = cx + dx1;
        s_tick_pts[i][0].y = cy + dy1;
        s_tick_pts[i][1].x = cx + dx2;
        s_tick_pts[i][1].y = cy + dy2;

        lv_obj_t *tk = lv_line_create(dial);
        lv_line_set_points(tk, s_tick_pts[i], 2);
        lv_obj_set_style_line_width(tk, major ? 2 : 1, 0);
        lv_obj_set_style_line_color(tk, major ? accent : tick_dim, 0);
        lv_obj_set_style_line_rounded(tk, true, 0);
    }

    s_hand_hour = lv_line_create(dial);
    lv_obj_set_style_line_width(s_hand_hour, 4, 0);
    lv_obj_set_style_line_color(s_hand_hour, ui_text_color(), 0);
    lv_obj_set_style_line_rounded(s_hand_hour, true, 0);

    s_hand_min = lv_line_create(dial);
    lv_obj_set_style_line_width(s_hand_min, 3, 0);
    lv_obj_set_style_line_color(s_hand_min, ui_text_body_color(), 0);
    lv_obj_set_style_line_rounded(s_hand_min, true, 0);

    s_hand_sec = lv_line_create(dial);
    lv_obj_set_style_line_width(s_hand_sec, 2, 0);
    lv_obj_set_style_line_color(s_hand_sec, accent, 0);
    lv_obj_set_style_line_rounded(s_hand_sec, true, 0);

    lv_obj_t *pivot = lv_obj_create(dial);
    lv_obj_remove_style_all(pivot);
    lv_obj_set_size(pivot, 8, 8);
    lv_obj_set_style_radius(pivot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(pivot, accent, 0);
    lv_obj_set_style_bg_opa(pivot, LV_OPA_COVER, 0);
    lv_obj_center(pivot);

    lv_obj_t *pill = ui_create_card(p, 200, 44, 12, 8);
    lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, 186);

    s_date_lbl = lv_label_create(pill);
    lv_obj_set_style_text_font(s_date_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_date_lbl, ui_text_color(), 0);
    lv_obj_center(s_date_lbl);
}

static void build_clock_orbital(lv_obj_t *p) {
    s_orb_sec_arc = lv_arc_create(p);
    lv_obj_set_size(s_orb_sec_arc, 162, 162);
    lv_arc_set_rotation(s_orb_sec_arc, 270);
    lv_arc_set_bg_angles(s_orb_sec_arc, 0, 360);
    lv_arc_set_range(s_orb_sec_arc, 0, 100);
    lv_obj_remove_style(s_orb_sec_arc, NULL, LV_PART_KNOB);
    lv_obj_set_clickable(s_orb_sec_arc, false);
    lv_obj_set_style_arc_width(s_orb_sec_arc, 8, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_orb_sec_arc, 8, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_orb_sec_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_orb_sec_arc, ui_track_color(), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_orb_sec_arc, ui_accent_color(), LV_PART_INDICATOR);
    lv_obj_align(s_orb_sec_arc, LV_ALIGN_TOP_MID, 0, 12);

    s_orb_min_arc = lv_arc_create(p);
    lv_obj_set_size(s_orb_min_arc, 130, 130);
    lv_arc_set_rotation(s_orb_min_arc, 270);
    lv_arc_set_bg_angles(s_orb_min_arc, 0, 360);
    lv_arc_set_range(s_orb_min_arc, 0, 100);
    lv_obj_remove_style(s_orb_min_arc, NULL, LV_PART_KNOB);
    lv_obj_set_clickable(s_orb_min_arc, false);
    lv_obj_set_style_arc_width(s_orb_min_arc, 7, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_orb_min_arc, 7, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_orb_min_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_orb_min_arc, ui_track_color(), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_orb_min_arc, ui_blue_color(), LV_PART_INDICATOR);
    lv_obj_align(s_orb_min_arc, LV_ALIGN_TOP_MID, 0, 28);

    s_big_hm_lbl = lv_label_create(p);
    lv_obj_set_style_text_font(s_big_hm_lbl, &font_sarasa_28, 0);
    lv_obj_set_style_text_color(s_big_hm_lbl, ui_text_color(), 0);
    lv_obj_align(s_big_hm_lbl, LV_ALIGN_TOP_MID, 0, 72);

    s_sec_lbl = lv_label_create(p);
    lv_obj_set_style_text_font(s_sec_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_sec_lbl, LV_ALIGN_TOP_MID, 0, 106);

    lv_obj_t *pill = ui_create_card(p, 200, 44, 12, 8);
    lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, 186);

    s_date_lbl = lv_label_create(pill);
    lv_obj_set_style_text_font(s_date_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_date_lbl, ui_text_body_color(), 0);
    lv_obj_center(s_date_lbl);
}

static void build_page0(lv_obj_t *p) {
    switch (app_settings_get()->clock_theme) {
    case 1:  build_clock_big_digital(p); break;
    case 2:  build_clock_analog(p); break;
    case 3:  build_clock_orbital(p); break;
    default: build_clock_minimal(p); break;
    }
}

static void build_page1(lv_obj_t *p) {
    lv_obj_t *hero = ui_create_card(p, 206, 92, 14, 12);
    lv_obj_align(hero, LV_ALIGN_TOP_MID, 0, 12);

    s_cal_day_num = lv_label_create(hero);
    lv_obj_set_style_text_font(s_cal_day_num, &font_sarasa_48, 0);
    lv_obj_set_style_text_color(s_cal_day_num, ui_text_color(), 0);
    lv_obj_align(s_cal_day_num, LV_ALIGN_LEFT_MID, 2, 0);

    s_cal_wday_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_cal_wday_lbl, &font_sarasa_18, 0);
    lv_obj_align(s_cal_wday_lbl, LV_ALIGN_TOP_RIGHT, -2, 8);

    s_cal_mon_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_cal_mon_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_cal_mon_lbl, ui_text_body_color(), 0);
    lv_obj_align(s_cal_mon_lbl, LV_ALIGN_BOTTOM_RIGHT, -2, -8);

    lv_obj_t *week_card = ui_create_card(p, 206, 68, 12, 8);
    lv_obj_align(week_card, LV_ALIGN_TOP_MID, 0, 114);

    const char **dnames = i18n_cal_day_names();
    for (int i = 0; i < 7; i++) {
        const int32_t col_x = 4 + i * 27;
        lv_obj_t *hdr = lv_label_create(week_card);
        lv_label_set_text(hdr, dnames[i]);
        lv_obj_set_style_text_font(hdr, &font_sarasa_14, 0);
        lv_obj_set_style_text_color(hdr, ui_text_dim_color(), 0);
        lv_obj_set_pos(hdr, col_x + 5, 0);

        lv_obj_t *pill = lv_obj_create(week_card);
        lv_obj_remove_style_all(pill);
        lv_obj_set_size(pill, 24, 24);
        lv_obj_set_style_radius(pill, 7, 0);
        lv_obj_set_pos(pill, col_x, 22);
        s_cal_week_pills[i] = pill;

        lv_obj_t *num = lv_label_create(pill);
        lv_obj_set_style_text_font(num, &font_sarasa_14, 0);
        lv_obj_center(num);
        s_cal_week_nums[i] = num;
    }

    lv_obj_t *prog_card = ui_create_card(p, 206, 44, 10, 10);
    lv_obj_align(prog_card, LV_ALIGN_TOP_MID, 0, 192);

    s_cal_prog_lbl = lv_label_create(prog_card);
    lv_obj_set_style_text_font(s_cal_prog_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_cal_prog_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_cal_prog_lbl, LV_ALIGN_TOP_LEFT, 0, -2);

    lv_obj_t *track = lv_obj_create(prog_card);
    lv_obj_remove_style_all(track);
    lv_obj_set_size(track, 184, 5);
    lv_obj_set_style_radius(track, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(track, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_align(track, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    s_cal_prog_fill = lv_obj_create(track);
    lv_obj_remove_style_all(s_cal_prog_fill);
    lv_obj_set_size(s_cal_prog_fill, 0, 5);
    lv_obj_set_style_radius(s_cal_prog_fill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_cal_prog_fill, LV_OPA_COVER, 0);
}

static void add_p2_stat_row(lv_obj_t *parent, int idx, str_id_t lbl_id,
                            int32_t y, int32_t bar_w, bool show_val) {
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, i18n_str(lbl_id));
    lv_obj_set_style_text_font(lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(lbl, ui_text_sub_color(), 0);
    lv_obj_set_pos(lbl, 0, y);

    lv_obj_t *trk = lv_obj_create(parent);
    lv_obj_remove_style_all(trk);
    lv_obj_set_size(trk, bar_w, 6);
    lv_obj_set_style_radius(trk, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(trk, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(trk, LV_OPA_COVER, 0);
    lv_obj_set_pos(trk, 44, y + 5);
    lv_obj_set_scrollable(trk, false);

    lv_obj_t *fill = lv_obj_create(trk);
    lv_obj_remove_style_all(fill);
    lv_obj_set_size(fill, bar_w, 6);
    lv_obj_set_style_radius(fill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);
    lv_obj_set_pos(fill, 0, 0);
    s_p2_stat_bars[idx] = fill;

    if (show_val) {
        lv_obj_t *val = lv_label_create(parent);
        lv_obj_set_style_text_font(val, &font_sarasa_14, 0);
        lv_obj_set_style_text_color(val, ui_text_body_color(), 0);
        lv_obj_align(val, LV_ALIGN_TOP_RIGHT, 0, y);
        s_p2_stat_vals[idx] = val;
    }
}

static void build_page2(lv_obj_t *p) {
    user_profile_t prof;
    profile_store_copy(&prof);
    const home3_style_t style = (home3_style_t)prof.home3_style;
    const str_id_t stat_ids[4] = {
        STR_PET_LBL_H, STR_PET_LBL_W, STR_PET_LBL_M, STR_PET_LBL_E
    };

    const int32_t prof_h = (style == HOME3_STYLE_PROFILE) ? 140
                         : ((style == HOME3_STYLE_PET) ? 58 : 92);
    lv_obj_t *prof_card = ui_create_card(p, 206, prof_h, 14, 10);
    lv_obj_align(prof_card, LV_ALIGN_TOP_MID, 0, 12);

    s_p2_name_lbl = lv_label_create(prof_card);
    lv_obj_set_width(s_p2_name_lbl, 98);
    lv_label_set_long_mode(s_p2_name_lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(s_p2_name_lbl, &font_sarasa_18, 0);
    lv_obj_set_style_text_color(s_p2_name_lbl, ui_text_color(), 0);
    lv_obj_align(s_p2_name_lbl, LV_ALIGN_TOP_LEFT, 0, -2);

    s_p2_mood_pill = lv_obj_create(prof_card);
    lv_obj_remove_style_all(s_p2_mood_pill);
    lv_obj_set_size(s_p2_mood_pill, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_radius(s_p2_mood_pill, 7, 0);
    lv_obj_set_style_bg_opa(s_p2_mood_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_p2_mood_pill, 1, 0);
    lv_obj_set_style_pad_hor(s_p2_mood_pill, 6, 0);
    lv_obj_align(s_p2_mood_pill, LV_ALIGN_TOP_RIGHT, 0, -1);
    lv_obj_set_scrollable(s_p2_mood_pill, false);

    s_p2_mood_lbl = lv_label_create(s_p2_mood_pill);
    lv_obj_set_style_text_font(s_p2_mood_lbl, &font_sarasa_14, 0);
    lv_obj_center(s_p2_mood_lbl);

    if (style != HOME3_STYLE_PET) {
        s_p2_title_lbl = lv_label_create(prof_card);
        lv_obj_set_width(s_p2_title_lbl, 184);
        lv_label_set_long_mode(s_p2_title_lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_obj_set_style_text_font(s_p2_title_lbl, &font_sarasa_14, 0);
        lv_obj_set_style_text_color(s_p2_title_lbl, ui_accent_color(), 0);
        lv_obj_set_pos(s_p2_title_lbl, 0, 26);

        s_p2_sub_lbl = lv_label_create(prof_card);
        lv_obj_set_width(s_p2_sub_lbl, 184);
        lv_label_set_long_mode(s_p2_sub_lbl,
                               (style == HOME3_STYLE_PROFILE) ? LV_LABEL_LONG_WRAP
                                                              : LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_obj_set_style_text_font(s_p2_sub_lbl, &font_sarasa_14, 0);
        lv_obj_set_style_text_color(s_p2_sub_lbl, ui_text_body_color(), 0);
        lv_obj_set_pos(s_p2_sub_lbl, 0, 48);

        if (style == HOME3_STYLE_PROFILE) {
            s_p2_extra_lbl = lv_label_create(prof_card);
            lv_obj_set_width(s_p2_extra_lbl, 184);
            lv_label_set_long_mode(s_p2_extra_lbl, LV_LABEL_LONG_DOT);
            lv_obj_set_style_text_font(s_p2_extra_lbl, &font_sarasa_14, 0);
            lv_obj_set_style_text_color(s_p2_extra_lbl, ui_text_sub_color(), 0);
            lv_obj_align(s_p2_extra_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);
        }
    } else {
        s_p2_sub_lbl = lv_label_create(prof_card);
        lv_obj_set_width(s_p2_sub_lbl, 184);
        lv_label_set_long_mode(s_p2_sub_lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_obj_set_style_text_font(s_p2_sub_lbl, &font_sarasa_14, 0);
        lv_obj_set_style_text_color(s_p2_sub_lbl, ui_text_sub_color(), 0);
        lv_obj_align(s_p2_sub_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    }

    const int32_t pet_y = 12 + prof_h + 8;
    const int32_t pet_h = 222 - prof_h;
    lv_obj_t *pet_card = ui_create_card(p, 206, pet_h, 14, 10);
    lv_obj_align(pet_card, LV_ALIGN_TOP_MID, 0, pet_y);

    s_p2_pet_name_lbl = lv_label_create(pet_card);
    lv_obj_set_width(s_p2_pet_name_lbl, 112);
    lv_label_set_long_mode(s_p2_pet_name_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(s_p2_pet_name_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_p2_pet_name_lbl, ui_text_color(), 0);
    lv_obj_align(s_p2_pet_name_lbl, LV_ALIGN_TOP_LEFT, 0, -2);

    s_p2_pet_trust_lbl = lv_label_create(pet_card);
    lv_obj_set_style_text_font(s_p2_pet_trust_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_p2_pet_trust_lbl, LV_ALIGN_TOP_RIGHT, 0, -2);

    if (style == HOME3_STYLE_PROFILE) {
        s_p2_bar_w = 42;
        for (int i = 0; i < 4; i++) {
            lv_obj_t *trk = lv_obj_create(pet_card);
            lv_obj_remove_style_all(trk);
            lv_obj_set_size(trk, s_p2_bar_w, 6);
            lv_obj_set_style_radius(trk, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_color(trk, ui_track_color(), 0);
            lv_obj_set_style_bg_opa(trk, LV_OPA_COVER, 0);
            lv_obj_set_pos(trk, i * 47, 30);
            lv_obj_set_scrollable(trk, false);

            lv_obj_t *fill = lv_obj_create(trk);
            lv_obj_remove_style_all(fill);
            lv_obj_set_size(fill, s_p2_bar_w, 6);
            lv_obj_set_style_radius(fill, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);
            lv_obj_set_pos(fill, 0, 0);
            s_p2_stat_bars[i] = fill;
        }
    } else if (style == HOME3_STYLE_SPLIT) {
        s_p2_bar_w = 96;
        for (int i = 0; i < 4; i++) {
            add_p2_stat_row(pet_card, i, stat_ids[i], 20 + i * 20, s_p2_bar_w, true);
        }
    } else {
        s_p2_bar_w = 96;
        for (int i = 0; i < 4; i++) {
            add_p2_stat_row(pet_card, i, stat_ids[i], 24 + i * 24, s_p2_bar_w, true);
        }
        s_p2_pet_state_lbl = lv_label_create(pet_card);
        lv_obj_set_style_text_font(s_p2_pet_state_lbl, &font_sarasa_14, 0);
        lv_obj_set_style_text_color(s_p2_pet_state_lbl, ui_text_sub_color(), 0);
        lv_obj_align(s_p2_pet_state_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    }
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
    lv_obj_set_style_arc_color(s_bat_arc, ui_track_color(), LV_PART_MAIN);
    lv_obj_align(s_bat_arc, LV_ALIGN_TOP_MID, 0, -2);

    s_bat_big_lbl = lv_label_create(s_bat_arc);
    lv_obj_set_style_text_font(s_bat_big_lbl, &font_sarasa_28, 0);
    lv_obj_align(s_bat_big_lbl, LV_ALIGN_CENTER, 0, -2);

    s_bat_mv_lbl = lv_label_create(bat_card);
    lv_obj_set_style_text_font(s_bat_mv_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_bat_mv_lbl, ui_text_body_color(), 0);
    lv_obj_align(s_bat_mv_lbl, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_obj_t *left_tile = ui_create_card(p, 99, 70, 12, 10);
    lv_obj_align(left_tile, LV_ALIGN_TOP_LEFT, 17, 162);

    s_bat_chip_lbl = lv_label_create(left_tile);
    lv_obj_set_style_text_font(s_bat_chip_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_bat_chip_lbl, ui_text_color(), 0);
    lv_obj_align(s_bat_chip_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    s_bat_mm_lbl = lv_label_create(left_tile);
    lv_obj_set_style_text_font(s_bat_mm_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_bat_mm_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_bat_mm_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_t *right_tile = ui_create_card(p, 99, 70, 12, 10);
    lv_obj_align(right_tile, LV_ALIGN_TOP_RIGHT, -17, 162);

    s_aud_state_lbl = lv_label_create(right_tile);
    lv_obj_set_style_text_font(s_aud_state_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_aud_state_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    s_aud_vol_lbl = lv_label_create(right_tile);
    lv_obj_set_style_text_font(s_aud_vol_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_aud_vol_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_aud_vol_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);
}

void ui_home_enter(lv_obj_t *viewport) {
    s_last_hm_key = -1;
    s_last_mday = -1;
    s_last_cal_yday = -1;
    s_last_glance[0] = '\0';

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
    s_big_hm_lbl = NULL;
    s_sec_lbl = NULL;
    s_date_lbl = NULL;
    s_sec_fill = NULL;
    s_glance_lbl = NULL;
    s_apps_cue_lbl = NULL;
    s_hand_hour = NULL;
    s_hand_min = NULL;
    s_hand_sec = NULL;
    s_orb_sec_arc = NULL;
    s_orb_min_arc = NULL;
    s_cal_day_num = NULL;
    s_cal_wday_lbl = NULL;
    s_cal_mon_lbl = NULL;
    for (int i = 0; i < 7; i++) {
        s_cal_week_pills[i] = NULL;
        s_cal_week_nums[i] = NULL;
    }
    s_cal_prog_lbl = NULL;
    s_cal_prog_fill = NULL;
    s_p2_name_lbl = NULL;
    s_p2_mood_pill = NULL;
    s_p2_mood_lbl = NULL;
    s_p2_title_lbl = NULL;
    s_p2_sub_lbl = NULL;
    s_p2_extra_lbl = NULL;
    s_p2_pet_name_lbl = NULL;
    s_p2_pet_state_lbl = NULL;
    s_p2_pet_trust_lbl = NULL;
    for (int i = 0; i < 4; i++) {
        s_p2_stat_bars[i] = NULL;
        s_p2_stat_vals[i] = NULL;
    }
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
    refresh_page(s_page);
    if (s_pager) {
        lv_obj_scroll_to_y(s_pager, s_page * UI_VIEWPORT_H, LV_ANIM_ON);
    }
    update_page_dots(true);
    ui_shell_set_status_title(NULL);
}

void ui_home_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
        if (s_page == 0) {
            const uint8_t next_theme =
                (uint8_t)((app_settings_get()->clock_theme + 1U) % APP_CLOCK_THEME_COUNT);
            app_settings_set_clock_theme(next_theme);
            app_settings_save();
            ui_shell_reload_view();
        } else {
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
    refresh_page(s_page);
}

void ui_home_refresh_theme(void) {
    s_last_hm_key = -1;
    s_last_mday = -1;
    s_last_cal_yday = -1;
    s_last_glance[0] = '\0';
    refresh_all_pages();
    update_page_dots(false);
}

const char *ui_home_status_label(void) {
    if (s_page == 0) return "RELIQUARY";
    return "";
}
