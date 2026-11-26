#include "ui_app.h"
#include "ui_theme.h"
#include "rtc_clock.h"
#include <stdio.h>
#include <time.h>

static int s_show_year = 2026;
static int s_show_month = 1;
static lv_calendar_date_t s_today_hl;

static lv_obj_t *s_month_lbl;
static lv_obj_t *s_today_badge;
static lv_obj_t *s_cal;

static const char *const DAY_NAMES[7] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
static const char *const MONTH_NAMES[12] = {
    "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
    "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"
};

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
                              MONTH_NAMES[(s_show_month - 1) % 12], s_show_year);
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
        s_today_hl.year = (uint16_t)cur_y;
        s_today_hl.month = (uint8_t)cur_m;
        s_today_hl.day = (uint8_t)cur_d;
        lv_calendar_set_today_date(s_cal, (uint32_t)cur_y, (uint32_t)cur_m, (uint32_t)cur_d);
        lv_calendar_set_month_shown(s_cal, (uint32_t)s_show_year, (uint32_t)s_show_month);
    }
}

static void calendar_enter(lv_obj_t *viewport) {
    struct tm t;
    rtc_clock_get(&t);
    s_show_year = t.tm_year + 1900;
    s_show_month = t.tm_mon + 1;

    lv_obj_t *top = lv_obj_create(viewport);
    lv_obj_remove_style_all(top);
    lv_obj_set_size(top, 212, 26);
    lv_obj_align(top, LV_ALIGN_TOP_MID, 0, 6);

    s_month_lbl = lv_label_create(top);
    lv_obj_set_style_text_font(s_month_lbl, &font_harmony_18, 0);
    lv_obj_align(s_month_lbl, LV_ALIGN_LEFT_MID, 2, 0);

    s_today_badge = lv_obj_create(top);
    lv_obj_remove_style_all(s_today_badge);
    lv_obj_set_size(s_today_badge, 48, 20);
    lv_obj_set_style_radius(s_today_badge, 8, 0);
    lv_obj_set_style_bg_color(s_today_badge, lv_color_hex(UI_CARD_SEL), 0);
    lv_obj_set_style_bg_opa(s_today_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_today_badge, 1, 0);
    lv_obj_align(s_today_badge, LV_ALIGN_RIGHT_MID, -2, 0);

    lv_obj_t *tb_lbl = lv_label_create(s_today_badge);
    lv_label_set_text(tb_lbl, "Today");
    lv_obj_set_style_text_font(tb_lbl, &font_harmony_14, 0);
    lv_obj_set_style_text_color(tb_lbl, lv_color_hex(UI_TEXT), 0);
    lv_obj_center(tb_lbl);

    s_cal = lv_calendar_create(viewport);
    lv_obj_set_size(s_cal, 214, 186);
    lv_obj_align(s_cal, LV_ALIGN_TOP_MID, 0, 36);
    lv_obj_set_style_bg_color(s_cal, lv_color_hex(UI_CARD), 0);
    lv_obj_set_style_bg_opa(s_cal, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_cal, lv_color_hex(UI_BORDER), 0);
    lv_obj_set_style_border_width(s_cal, 1, 0);
    lv_obj_set_style_radius(s_cal, 12, 0);
    lv_obj_set_style_pad_all(s_cal, 6, 0);
    lv_calendar_set_day_names(s_cal, (const char **)DAY_NAMES);

    lv_obj_t *btnm = lv_calendar_get_btnmatrix(s_cal);
    if (btnm) {
        lv_obj_set_style_bg_opa(btnm, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(btnm, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_row(btnm, 2, LV_PART_MAIN);
        lv_obj_set_style_pad_column(btnm, 2, LV_PART_MAIN);

        lv_obj_set_style_text_font(btnm, &font_harmony_14, LV_PART_ITEMS);
        lv_obj_set_style_text_color(btnm, lv_color_hex(UI_TEXT), LV_PART_ITEMS);
        lv_obj_set_style_bg_opa(btnm, LV_OPA_TRANSP, LV_PART_ITEMS);
        lv_obj_set_style_border_width(btnm, 0, LV_PART_ITEMS);
        lv_obj_set_style_radius(btnm, 6, LV_PART_ITEMS);

        lv_obj_set_style_text_color(btnm, lv_color_hex(UI_TEXT_DIM),
                                    LV_PART_ITEMS | LV_STATE_DISABLED);

        lv_obj_add_event_cb(btnm, btnm_draw_cb, LV_EVENT_DRAW_TASK_ADDED, NULL);
    }

    lv_obj_t *hint = lv_label_create(viewport);
    lv_label_set_text(hint, "UP/DN Month · OK Today");
    lv_obj_set_style_text_font(hint, &font_harmony_14, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(UI_TEXT_DIM), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -4);

    refresh_calendar();
    ui_shell_set_footer_hint("UP/DN Month · Hold Back");
}

static void calendar_exit(void) {
    s_month_lbl = NULL;
    s_today_badge = NULL;
    s_cal = NULL;
}

static void shift_month(int delta) {
    int m = s_show_month + delta;
    if (m < 1) {
        m = 12;
        if (s_show_year > 2024) s_show_year--;
    } else if (m > 12) {
        m = 1;
        if (s_show_year < 2099) s_show_year++;
    }
    s_show_month = m;
    refresh_calendar();
}

static void calendar_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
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
}

static void calendar_preview(char *buf, size_t len) {
    static const char *const short_mon[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    struct tm t;
    rtc_clock_get(&t);
    const int m = (t.tm_mon >= 0 && t.tm_mon < 12) ? t.tm_mon : 0;
    snprintf(buf, len, "%s %02d", short_mon[m], t.tm_mday);
}

const ui_app_desc_t g_app_calendar = {
    .id = "calendar",
    .title = "Calendar",
    .subtitle = "Monthly View",
    .icon = LV_SYMBOL_LIST,
    .badge_color = 0x5EEAD4,
    .enter = calendar_enter,
    .exit = calendar_exit,
    .on_key = calendar_on_key,
    .on_tick = NULL,
    .preview = calendar_preview,
};
