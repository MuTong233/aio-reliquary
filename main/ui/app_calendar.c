#include "ui_app.h"
#include "ui_theme.h"
#include "i18n.h"
#include "rtc_clock.h"
#include <stdbool.h>
#include <stdio.h>
#include <time.h>

#define CAL_YEAR_MIN 1970
#define CAL_YEAR_MAX 2099

typedef enum {
    CAL_MODE_BROWSE = 0,
    CAL_MODE_JUMP_YEAR,
    CAL_MODE_JUMP_MONTH,
} cal_mode_t;

static int s_show_year = 2026;
static int s_show_month = 1;
static int s_jump_year = 2026;
static int s_jump_month = 1;
static cal_mode_t s_mode = CAL_MODE_BROWSE;

static lv_obj_t *s_month_lbl;
static lv_obj_t *s_today_badge;
static lv_obj_t *s_cal;
static lv_obj_t *s_jump_card;
static lv_obj_t *s_jump_year_box;
static lv_obj_t *s_jump_year_lbl;
static lv_obj_t *s_jump_mon_box;
static lv_obj_t *s_jump_mon_lbl;

static void btnm_draw_cb(lv_event_t *e) {
    lv_draw_task_t *draw_task = lv_event_get_draw_task(e);
    if (!draw_task) return;
    lv_draw_dsc_base_t *base_dsc = (lv_draw_dsc_base_t *)lv_draw_task_get_draw_dsc(draw_task);
    if (!base_dsc || base_dsc->part != LV_PART_ITEMS) return;

    lv_obj_t *obj = lv_event_get_target_obj(e);
    const uint32_t id = base_dsc->id1;

    if (lv_buttonmatrix_has_button_ctrl(obj, id, LV_BUTTONMATRIX_CTRL_CUSTOM_1)) {
        lv_draw_fill_dsc_t *fill_dsc = lv_draw_task_get_fill_dsc(draw_task);
        lv_draw_border_dsc_t *border_dsc = lv_draw_task_get_border_dsc(draw_task);
        lv_draw_label_dsc_t *label_dsc = lv_draw_task_get_label_dsc(draw_task);
        if (fill_dsc) {
            fill_dsc->color = ui_accent_tint_color();
            fill_dsc->opa = LV_OPA_COVER;
        }
        if (border_dsc) {
            border_dsc->color = ui_accent_color();
            border_dsc->width = 1;
            border_dsc->opa = LV_OPA_COVER;
        }
        if (label_dsc) {
            label_dsc->color = ui_accent_color();
        }
    }
}

static void refresh_calendar(void) {
    struct tm t;
    rtc_clock_get(&t);
    const int cur_y = t.tm_year + 1900;
    const int cur_m = t.tm_mon + 1;
    const int cur_d = t.tm_mday;

    if (s_month_lbl) {
        lv_label_set_text_fmt(s_month_lbl, "%s %04d",
                              i18n_month_full((s_show_month - 1) % 12), s_show_year);
        lv_obj_set_style_text_color(s_month_lbl, ui_accent_color(), 0);
    }

    if (s_today_badge) {
        if (s_show_year == cur_y && s_show_month == cur_m) {
            lv_obj_set_hidden(s_today_badge, true);
        } else {
            lv_obj_set_hidden(s_today_badge, false);
            lv_obj_set_style_border_color(s_today_badge, ui_accent_color(), 0);
        }
    }

    if (s_cal) {
        lv_calendar_set_today_date(s_cal, (uint32_t)cur_y, (uint32_t)cur_m, (uint32_t)cur_d);
        lv_calendar_set_month_shown(s_cal, (uint32_t)s_show_year, (uint32_t)s_show_month);
    }
}

static void refresh_jump_modal(void) {
    if (!s_jump_card) return;
    if (s_mode == CAL_MODE_BROWSE) {
        lv_obj_set_hidden(s_jump_card, true);
        ui_shell_set_footer_hint(i18n_str(STR_HINT_CALENDAR));
        return;
    }

    const lv_color_t accent = ui_accent_color();
    const lv_color_t tint = ui_accent_tint_color();
    const bool edit_year = (s_mode == CAL_MODE_JUMP_YEAR);

    lv_obj_set_hidden(s_jump_card, false);
    if (s_jump_year_box && s_jump_year_lbl) {
        lv_obj_set_style_bg_color(s_jump_year_box, edit_year ? tint : ui_card_color(), 0);
        lv_obj_set_style_border_color(s_jump_year_box, edit_year ? accent : ui_border_color(), 0);
        lv_label_set_text_fmt(s_jump_year_lbl, "%04d", s_jump_year);
        lv_obj_set_style_text_color(s_jump_year_lbl, edit_year ? accent : ui_text_color(), 0);
    }
    if (s_jump_mon_box && s_jump_mon_lbl) {
        lv_obj_set_style_bg_color(s_jump_mon_box, !edit_year ? tint : ui_card_color(), 0);
        lv_obj_set_style_border_color(s_jump_mon_box, !edit_year ? accent : ui_border_color(), 0);
        lv_label_set_text(s_jump_mon_lbl, i18n_month_short((s_jump_month - 1) % 12));
        lv_obj_set_style_text_color(s_jump_mon_lbl, !edit_year ? accent : ui_text_color(), 0);
    }
    ui_shell_set_footer_hint(i18n_str(STR_CAL_JUMP_HINT));
}

static void calendar_enter(lv_obj_t *viewport) {
    struct tm t;
    rtc_clock_get(&t);
    s_show_year = t.tm_year + 1900;
    s_show_month = t.tm_mon + 1;
    s_jump_year = s_show_year;
    s_jump_month = s_show_month;
    s_mode = CAL_MODE_BROWSE;

    lv_obj_t *top = lv_obj_create(viewport);
    lv_obj_remove_style_all(top);
    lv_obj_set_size(top, 212, 26);
    lv_obj_align(top, LV_ALIGN_TOP_MID, 0, 8);

    s_month_lbl = lv_label_create(top);
    lv_obj_set_style_text_font(s_month_lbl, &font_sarasa_18, 0);
    lv_obj_align(s_month_lbl, LV_ALIGN_LEFT_MID, 2, 0);

    s_today_badge = lv_obj_create(top);
    lv_obj_remove_style_all(s_today_badge);
    lv_obj_set_size(s_today_badge, 52, 20);
    lv_obj_set_style_radius(s_today_badge, 8, 0);
    lv_obj_set_style_bg_color(s_today_badge, ui_card_sel_color(), 0);
    lv_obj_set_style_bg_opa(s_today_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_today_badge, 1, 0);
    lv_obj_align(s_today_badge, LV_ALIGN_RIGHT_MID, -2, 0);

    lv_obj_t *tb_lbl = lv_label_create(s_today_badge);
    lv_label_set_text(tb_lbl, i18n_str(STR_CAL_TODAY));
    lv_obj_set_style_text_font(tb_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(tb_lbl, ui_text_color(), 0);
    lv_obj_center(tb_lbl);

    s_cal = lv_calendar_create(viewport);
    lv_obj_set_size(s_cal, 214, 194);
    lv_obj_align(s_cal, LV_ALIGN_TOP_MID, 0, 38);
    lv_obj_set_style_bg_color(s_cal, ui_card_color(), 0);
    lv_obj_set_style_bg_opa(s_cal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_cal, ui_border_color(), 0);
    lv_obj_set_style_border_width(s_cal, 1, 0);
    lv_obj_set_style_radius(s_cal, 12, 0);
    lv_obj_set_style_pad_all(s_cal, 6, 0);
    lv_calendar_set_day_names(s_cal, i18n_cal_day_names());

    lv_obj_t *btnm = lv_calendar_get_btnmatrix(s_cal);
    if (btnm) {
        lv_obj_set_style_bg_opa(btnm, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(btnm, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_row(btnm, 2, LV_PART_MAIN);
        lv_obj_set_style_pad_column(btnm, 2, LV_PART_MAIN);

        lv_obj_set_style_text_font(btnm, &font_sarasa_14, LV_PART_ITEMS);
        lv_obj_set_style_text_color(btnm, ui_text_color(), LV_PART_ITEMS);
        lv_obj_set_style_bg_opa(btnm, LV_OPA_TRANSP, LV_PART_ITEMS);
        lv_obj_set_style_border_width(btnm, 0, LV_PART_ITEMS);
        lv_obj_set_style_radius(btnm, 6, LV_PART_ITEMS);

        lv_obj_set_style_text_color(btnm, ui_text_dim_color(),
                                    LV_PART_ITEMS | LV_STATE_DISABLED);

        lv_obj_add_event_cb(btnm, btnm_draw_cb, LV_EVENT_DRAW_TASK_ADDED, NULL);
    }

    /* Month/Year Jump Modal Overlay */
    s_jump_card = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_jump_card);
    lv_obj_set_size(s_jump_card, 204, 132);
    lv_obj_set_style_radius(s_jump_card, 14, 0);
    lv_obj_set_style_bg_color(s_jump_card, ui_card_sel_color(), 0);
    lv_obj_set_style_bg_opa(s_jump_card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_jump_card, 2, 0);
    lv_obj_set_style_border_color(s_jump_card, ui_accent_color(), 0);
    lv_obj_set_style_pad_all(s_jump_card, 10, 0);
    lv_obj_align(s_jump_card, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_scrollable(s_jump_card, false);
    lv_obj_set_hidden(s_jump_card, true);

    lv_obj_t *jtitle = lv_label_create(s_jump_card);
    lv_label_set_text(jtitle, i18n_str(STR_CAL_JUMP_TITLE));
    lv_obj_set_style_text_font(jtitle, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(jtitle, ui_text_color(), 0);
    lv_obj_align(jtitle, LV_ALIGN_TOP_MID, 0, 0);

    s_jump_year_box = lv_obj_create(s_jump_card);
    lv_obj_remove_style_all(s_jump_year_box);
    lv_obj_set_size(s_jump_year_box, 86, 48);
    lv_obj_set_style_radius(s_jump_year_box, 10, 0);
    lv_obj_set_style_bg_opa(s_jump_year_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_jump_year_box, 2, 0);
    lv_obj_align(s_jump_year_box, LV_ALIGN_LEFT_MID, 2, 4);
    lv_obj_set_scrollable(s_jump_year_box, false);

    s_jump_year_lbl = lv_label_create(s_jump_year_box);
    lv_obj_set_style_text_font(s_jump_year_lbl, &font_sarasa_18, 0);
    lv_obj_center(s_jump_year_lbl);

    s_jump_mon_box = lv_obj_create(s_jump_card);
    lv_obj_remove_style_all(s_jump_mon_box);
    lv_obj_set_size(s_jump_mon_box, 86, 48);
    lv_obj_set_style_radius(s_jump_mon_box, 10, 0);
    lv_obj_set_style_bg_opa(s_jump_mon_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_jump_mon_box, 2, 0);
    lv_obj_align(s_jump_mon_box, LV_ALIGN_RIGHT_MID, -2, 4);
    lv_obj_set_scrollable(s_jump_mon_box, false);

    s_jump_mon_lbl = lv_label_create(s_jump_mon_box);
    lv_obj_set_style_text_font(s_jump_mon_lbl, &font_sarasa_18, 0);
    lv_obj_center(s_jump_mon_lbl);

    lv_obj_t *jhint = lv_label_create(s_jump_card);
    lv_label_set_text(jhint, i18n_str(STR_CAL_JUMP_HINT));
    lv_obj_set_style_text_font(jhint, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(jhint, ui_text_sub_color(), 0);
    lv_obj_align(jhint, LV_ALIGN_BOTTOM_MID, 0, 0);

    refresh_calendar();
    refresh_jump_modal();
}

static void calendar_exit(void) {
    s_mode = CAL_MODE_BROWSE;
    s_month_lbl = NULL;
    s_today_badge = NULL;
    s_cal = NULL;
    s_jump_card = NULL;
    s_jump_year_box = NULL;
    s_jump_year_lbl = NULL;
    s_jump_mon_box = NULL;
    s_jump_mon_lbl = NULL;
}

static void shift_month(int delta) {
    int m = s_show_month + delta;
    if (m < 1) {
        m = 12;
        if (s_show_year > CAL_YEAR_MIN) s_show_year--;
    } else if (m > 12) {
        m = 1;
        if (s_show_year < CAL_YEAR_MAX) s_show_year++;
    }
    s_show_month = m;
    refresh_calendar();
}

static void adjust_jump(int delta) {
    const int span = CAL_YEAR_MAX - CAL_YEAR_MIN + 1;
    if (s_mode == CAL_MODE_JUMP_YEAR) {
        int off = (s_jump_year - CAL_YEAR_MIN + delta) % span;
        if (off < 0) off += span;
        s_jump_year = CAL_YEAR_MIN + off;
    } else if (s_mode == CAL_MODE_JUMP_MONTH) {
        int m = (s_jump_month - 1 + delta) % 12;
        if (m < 0) m += 12;
        s_jump_month = m + 1;
    }
    refresh_jump_modal();
}

static void commit_jump(void) {
    s_show_year = s_jump_year;
    s_show_month = s_jump_month;
    s_mode = CAL_MODE_BROWSE;
    refresh_jump_modal();
    refresh_calendar();
}

static void calendar_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (s_mode == CAL_MODE_BROWSE) {
        if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
            s_jump_year = s_show_year;
            s_jump_month = s_show_month;
            s_mode = CAL_MODE_JUMP_YEAR;
            refresh_jump_modal();
            return;
        }
        if (ev != BSP_BTN_CLICK) return;

        if (btn == BSP_BTN_UP) {
            shift_month(-1);
        } else if (btn == BSP_BTN_DOWN) {
            shift_month(1);
        } else if (btn == BSP_BTN_OK) {
            struct tm t;
            rtc_clock_get(&t);
            s_show_year = t.tm_year + 1900;
            s_show_month = t.tm_mon + 1;
            refresh_calendar();
        }
        return;
    }

    if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
        commit_jump();
        return;
    }
    if (ev == BSP_BTN_LONG && (btn == BSP_BTN_UP || btn == BSP_BTN_DOWN)) {
        const int step = (s_mode == CAL_MODE_JUMP_YEAR) ? 10 : 3;
        adjust_jump(btn == BSP_BTN_UP ? step : -step);
        return;
    }
    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP) {
        adjust_jump(1);
    } else if (btn == BSP_BTN_DOWN) {
        adjust_jump(-1);
    } else if (btn == BSP_BTN_OK) {
        if (s_mode == CAL_MODE_JUMP_YEAR) {
            s_mode = CAL_MODE_JUMP_MONTH;
            refresh_jump_modal();
        } else {
            commit_jump();
        }
    }
}

static bool calendar_on_back(void) {
    if (s_mode != CAL_MODE_BROWSE) {
        s_mode = CAL_MODE_BROWSE;
        refresh_jump_modal();
        return true;
    }
    return false;
}

static void calendar_preview(char *buf, size_t len) {
    struct tm t;
    rtc_clock_get(&t);
    const int m = (t.tm_mon >= 0 && t.tm_mon < 12) ? t.tm_mon : 0;
    snprintf(buf, len, "%s %02d", i18n_month_short(m), t.tm_mday);
}

const ui_app_desc_t g_app_calendar = {
    .id = "calendar",
    .title_id = STR_APP_CALENDAR,
    .subtitle_id = STR_SUB_CALENDAR,
    .icon = LV_SYMBOL_LIST,
    .badge_color = 0x14B8A6,
    .enter = calendar_enter,
    .exit = calendar_exit,
    .on_key = calendar_on_key,
    .on_tick = NULL,
    .preview = calendar_preview,
    .on_back = calendar_on_back,
};
