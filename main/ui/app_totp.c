#include "ui_app.h"
#include "ui_theme.h"
#include "app_settings.h"
#include "i18n.h"
#include "rtc_clock.h"
#include "time_fmt.h"
#include "totp_core.h"
#include <stdint.h>
#include <stdio.h>
#include <time.h>

typedef struct {
    const char *issuer;
    const char *account;
    const uint8_t key[21]; /* 20-byte ASCII demo secret + NUL */
} totp_demo_acct_t;

static const totp_demo_acct_t DEMO_ACCOUNTS[] = {
    { "GitHub", "demo@rfc6238",  "12345678901234567890" },
    { "Cloud",  "ops@reliquary", "AIO-RELIQUARY-DEMO-1" },
    { "Vault",  "key@local",     "RELIQUARY-2FA-TEST-2" },
};
#define ACCT_COUNT ((int)(sizeof(DEMO_ACCOUNTS) / sizeof(DEMO_ACCOUNTS[0])))

static int s_acct_idx = 0;
static int s_last_acct = -1;
static uint32_t s_last_code = UINT32_MAX;

static lv_obj_t *s_issuer_lbl;
static lv_obj_t *s_acct_lbl;
static lv_obj_t *s_idx_lbl;
static lv_obj_t *s_code_lbl;
static lv_obj_t *s_bar_fill;
static lv_obj_t *s_rem_lbl;
static lv_obj_t *s_note_lbl;

static void refresh_totp(void) {
    const totp_demo_acct_t *ac = &DEMO_ACCOUNTS[s_acct_idx];
    const time_t now = time(NULL);
    const uint64_t unix_sec = (now > 0) ? (uint64_t)now : 0ULL;
    const uint32_t code = totp_generate(ac->key, 20U, unix_sec, 30U, 6U);
    const uint32_t rem = 30U - (uint32_t)(unix_sec % 30ULL);

    if (s_acct_idx != s_last_acct) {
        s_last_acct = s_acct_idx;
        if (s_issuer_lbl) lv_label_set_text(s_issuer_lbl, ac->issuer);
        if (s_acct_lbl) lv_label_set_text(s_acct_lbl, ac->account);
        if (s_idx_lbl) lv_label_set_text_fmt(s_idx_lbl, "%d/%d", s_acct_idx + 1, ACCT_COUNT);
    }

    if (code != s_last_code) {
        s_last_code = code;
        if (s_code_lbl) {
            lv_label_set_text_fmt(s_code_lbl, "%03lu %03lu",
                                  (unsigned long)(code / 1000U),
                                  (unsigned long)(code % 1000U));
        }
    }

    lv_color_t col = ui_accent_color();
    if (rem <= 3U) col = ui_red_color();
    else if (rem <= 6U) col = ui_amber_color();

    if (s_bar_fill) {
        lv_obj_set_width(s_bar_fill, (182 * (int32_t)rem) / 30);
        lv_obj_set_style_bg_color(s_bar_fill, col, 0);
    }
    if (s_rem_lbl) {
        lv_label_set_text_fmt(s_rem_lbl, "%lus", (unsigned long)rem);
        lv_obj_set_style_text_color(s_rem_lbl, col, 0);
    }
    if (s_note_lbl) {
        struct tm t;
        char tbuf[16];
        rtc_clock_get(&t);
        time_fmt_hms(t.tm_hour, t.tm_min, t.tm_sec,
                     app_settings_get()->time_24h != 0U, tbuf, sizeof(tbuf));
        lv_label_set_text_fmt(s_note_lbl, "RTC %s", tbuf);
    }
}

static void totp_enter(lv_obj_t *viewport) {
    s_last_acct = -1;
    s_last_code = UINT32_MAX;
    lv_obj_t *top = ui_create_card(viewport, 206, 54, 12, 10);
    lv_obj_align(top, LV_ALIGN_TOP_MID, 0, 10);

    s_issuer_lbl = lv_label_create(top);
    lv_obj_set_style_text_font(s_issuer_lbl, &font_sarasa_18, 0);
    lv_obj_set_style_text_color(s_issuer_lbl, ui_text_color(), 0);
    lv_obj_align(s_issuer_lbl, LV_ALIGN_TOP_LEFT, 0, -2);

    s_acct_lbl = lv_label_create(top);
    lv_obj_set_style_text_font(s_acct_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_acct_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_acct_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 2);

    lv_obj_t *demo_badge = lv_obj_create(top);
    lv_obj_remove_style_all(demo_badge);
    lv_obj_set_size(demo_badge, 46, 18);
    lv_obj_set_style_radius(demo_badge, 7, 0);
    lv_obj_set_style_bg_color(demo_badge, ui_accent_tint_color(), 0);
    lv_obj_set_style_bg_opa(demo_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(demo_badge, 1, 0);
    lv_obj_set_style_border_color(demo_badge, ui_accent_color(), 0);
    lv_obj_align(demo_badge, LV_ALIGN_TOP_RIGHT, 0, 0);

    lv_obj_t *db_lbl = lv_label_create(demo_badge);
    lv_label_set_text(db_lbl, i18n_str(STR_TOTP_DEMO_BADGE));
    lv_obj_set_style_text_font(db_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(db_lbl, ui_accent_color(), 0);
    lv_obj_center(db_lbl);

    s_idx_lbl = lv_label_create(top);
    lv_obj_set_style_text_font(s_idx_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_idx_lbl, ui_text_dim_color(), 0);
    lv_obj_align(s_idx_lbl, LV_ALIGN_BOTTOM_RIGHT, 0, 2);

    lv_obj_t *hero = ui_create_card(viewport, 206, 110, 14, 12);
    lv_obj_align(hero, LV_ALIGN_TOP_MID, 0, 72);

    s_code_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_code_lbl, &font_sarasa_48, 0);
    lv_obj_set_style_text_color(s_code_lbl, ui_text_color(), 0);
    lv_obj_align(s_code_lbl, LV_ALIGN_TOP_MID, 0, 2);

    lv_obj_t *track = lv_obj_create(hero);
    lv_obj_remove_style_all(track);
    lv_obj_set_size(track, 182, 7);
    lv_obj_set_style_radius(track, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(track, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_align(track, LV_ALIGN_BOTTOM_LEFT, 0, -16);

    s_bar_fill = lv_obj_create(track);
    lv_obj_remove_style_all(s_bar_fill);
    lv_obj_set_size(s_bar_fill, 0, 7);
    lv_obj_set_style_radius(s_bar_fill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_bar_fill, LV_OPA_COVER, 0);

    s_rem_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_rem_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_rem_lbl, LV_ALIGN_BOTTOM_RIGHT, 0, 2);

    s_note_lbl = lv_label_create(viewport);
    lv_obj_set_style_text_font(s_note_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_note_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_note_lbl, LV_ALIGN_TOP_MID, 0, 192);

    refresh_totp();
    ui_shell_set_footer_hint(i18n_str(STR_HINT_TOTP));
}

static void totp_exit(void) {
    s_issuer_lbl = NULL;
    s_acct_lbl = NULL;
    s_idx_lbl = NULL;
    s_code_lbl = NULL;
    s_bar_fill = NULL;
    s_rem_lbl = NULL;
    s_note_lbl = NULL;
}

static void totp_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev != BSP_BTN_CLICK) return;
    if (btn == BSP_BTN_UP) {
        s_acct_idx = (s_acct_idx - 1 + ACCT_COUNT) % ACCT_COUNT;
        refresh_totp();
    } else if (btn == BSP_BTN_DOWN || btn == BSP_BTN_OK) {
        s_acct_idx = (s_acct_idx + 1) % ACCT_COUNT;
        refresh_totp();
    }
}

static void totp_on_tick(void) {
    refresh_totp();
}

static void totp_preview(char *buf, size_t len) {
    const time_t now = time(NULL);
    const uint64_t unix_sec = (now > 0) ? (uint64_t)now : 0ULL;
    const uint32_t code = totp_generate(DEMO_ACCOUNTS[s_acct_idx].key, 20U, unix_sec, 30U, 6U);
    snprintf(buf, len, "%03lu %03lu",
             (unsigned long)(code / 1000U), (unsigned long)(code % 1000U));
}

const ui_app_desc_t g_app_totp = {
    .id = "totp",
    .title_id = STR_APP_TOTP,
    .subtitle_id = STR_SUB_TOTP,
    .icon = LV_SYMBOL_EYE_OPEN,
    .badge_color = 0x6366F1,
    .enter = totp_enter,
    .exit = totp_exit,
    .on_key = totp_on_key,
    .on_tick = totp_on_tick,
    .preview = totp_preview,
};
