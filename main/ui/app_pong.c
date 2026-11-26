#include "ui_app.h"
#include "ui_theme.h"
#include "i18n.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define FIELD_W    212
#define FIELD_H    176
#define PAD_W      6
#define PAD_H      38
#define BALL_SZ    8
#define WIN_SCORE  7
#define Q_SHIFT    4

typedef enum {
    PONG_READY = 0,
    PONG_PLAYING,
    PONG_PAUSED,
    PONG_OVER,
} pong_state_t;

static pong_state_t s_state = PONG_READY;
static int s_score_you = 0;
static int s_score_cpu = 0;
static int s_rally = 0;
static bool s_up_held = false;
static bool s_down_held = false;

static int32_t s_you_y;
static int32_t s_cpu_y;
static int32_t s_ball_xq;
static int32_t s_ball_yq;
static int32_t s_vxq;
static int32_t s_vyq;

static lv_obj_t *s_score_you_lbl;
static lv_obj_t *s_score_cpu_lbl;
static lv_obj_t *s_rally_lbl;
static lv_obj_t *s_pad_you;
static lv_obj_t *s_pad_cpu;
static lv_obj_t *s_ball;
static lv_obj_t *s_overlay_pill;
static lv_obj_t *s_overlay_lbl;
static lv_timer_t *s_timer;

static int s_last_score_you = -1;
static int s_last_score_cpu = -1;
static int s_last_rally = -1;
static pong_state_t s_last_hud_state = (pong_state_t)-1;

static void reset_ball(int dir) {
    s_ball_xq = ((FIELD_W - BALL_SZ) / 2) << Q_SHIFT;
    s_ball_yq = ((FIELD_H - BALL_SZ) / 2) << Q_SHIFT;
    s_vxq = dir * 44; /* ~2.75 px/tick */
    s_vyq = ((s_score_you + s_score_cpu) & 1) ? 24 : -24;
    s_rally = 0;
}

static void reset_match(void) {
    s_score_you = 0;
    s_score_cpu = 0;
    s_you_y = (FIELD_H - PAD_H) / 2;
    s_cpu_y = (FIELD_H - PAD_H) / 2;
    reset_ball(1);
    s_state = PONG_READY;
}

static void refresh_sprites(void) {
    if (s_pad_you) lv_obj_set_y(s_pad_you, s_you_y);
    if (s_pad_cpu) lv_obj_set_y(s_pad_cpu, s_cpu_y);
    if (s_ball) lv_obj_set_pos(s_ball, s_ball_xq >> Q_SHIFT, s_ball_yq >> Q_SHIFT);
}

static void refresh_hud(void) {
    if (s_score_you != s_last_score_you) {
        s_last_score_you = s_score_you;
        if (s_score_you_lbl) {
            lv_label_set_text_fmt(s_score_you_lbl, "%s %d", i18n_str(STR_PONG_YOU), s_score_you);
            lv_obj_set_style_text_color(s_score_you_lbl, ui_accent_color(), 0);
        }
    }
    if (s_score_cpu != s_last_score_cpu) {
        s_last_score_cpu = s_score_cpu;
        if (s_score_cpu_lbl) {
            lv_label_set_text_fmt(s_score_cpu_lbl, "%d %s", s_score_cpu, i18n_str(STR_PONG_CPU));
            lv_obj_set_style_text_color(s_score_cpu_lbl, ui_red_color(), 0);
        }
    }
    if (s_rally != s_last_rally) {
        s_last_rally = s_rally;
        if (s_rally_lbl) {
            lv_label_set_text_fmt(s_rally_lbl, "%s %d", i18n_str(STR_PONG_RALLY), s_rally);
        }
    }
    if (s_state != s_last_hud_state) {
        s_last_hud_state = s_state;
        if (s_overlay_pill && s_overlay_lbl) {
            if (s_state == PONG_PLAYING) {
                lv_obj_set_hidden(s_overlay_pill, true);
            } else {
                lv_obj_set_hidden(s_overlay_pill, false);
                if (s_state == PONG_READY) {
                    lv_label_set_text(s_overlay_lbl, i18n_str(STR_PONG_READY));
                } else if (s_state == PONG_PAUSED) {
                    lv_label_set_text(s_overlay_lbl, i18n_str(STR_PONG_PAUSED));
                } else {
                    lv_label_set_text(s_overlay_lbl,
                                      (s_score_you >= WIN_SCORE) ? i18n_str(STR_PONG_WIN)
                                                                 : i18n_str(STR_PONG_LOSE));
                }
            }
        }
    }
}

static void refresh_hud_and_objs(void) {
    refresh_sprites();
    refresh_hud();
}

static void pong_step(lv_timer_t *t) {
    (void)t;
    if (s_state != PONG_PLAYING) return;

    if (s_up_held) s_you_y -= 4;
    if (s_down_held) s_you_y += 4;
    if (s_you_y < 4) s_you_y = 4;
    if (s_you_y > FIELD_H - PAD_H - 4) s_you_y = FIELD_H - PAD_H - 4;

    /* Fair AI tracking */
    const int32_t ball_cy = (s_ball_yq >> Q_SHIFT) + (BALL_SZ / 2);
    const int32_t cpu_cy = s_cpu_y + (PAD_H / 2);
    if (ball_cy > cpu_cy + 4) s_cpu_y += 3;
    else if (ball_cy < cpu_cy - 4) s_cpu_y -= 3;
    if (s_cpu_y < 4) s_cpu_y = 4;
    if (s_cpu_y > FIELD_H - PAD_H - 4) s_cpu_y = FIELD_H - PAD_H - 4;

    s_ball_xq += s_vxq;
    s_ball_yq += s_vyq;

    int32_t bx = s_ball_xq >> Q_SHIFT;
    int32_t by = s_ball_yq >> Q_SHIFT;

    if (by <= 2) {
        s_ball_yq = 2 << Q_SHIFT;
        s_vyq = -s_vyq;
    } else if (by >= FIELD_H - BALL_SZ - 2) {
        s_ball_yq = (FIELD_H - BALL_SZ - 2) << Q_SHIFT;
        s_vyq = -s_vyq;
    }

    const int32_t pad_you_x = 10;
    const int32_t pad_cpu_x = FIELD_W - 10 - PAD_W;

    bx = s_ball_xq >> Q_SHIFT;
    by = s_ball_yq >> Q_SHIFT;

    if (s_vxq < 0 && bx <= pad_you_x + PAD_W && bx + BALL_SZ >= pad_you_x) {
        if (by + BALL_SZ >= s_you_y && by <= s_you_y + PAD_H) {
            s_ball_xq = (pad_you_x + PAD_W) << Q_SHIFT;
            s_vxq = -s_vxq;
            if (s_vxq < 72) s_vxq += 3;
            const int32_t offset = (by + BALL_SZ / 2) - (s_you_y + PAD_H / 2);
            s_vyq = offset * 3;
            s_rally++;
        }
    } else if (s_vxq > 0 && bx + BALL_SZ >= pad_cpu_x && bx <= pad_cpu_x + PAD_W) {
        if (by + BALL_SZ >= s_cpu_y && by <= s_cpu_y + PAD_H) {
            s_ball_xq = (pad_cpu_x - BALL_SZ) << Q_SHIFT;
            s_vxq = -s_vxq;
            if (s_vxq > -72) s_vxq -= 3;
            const int32_t offset = (by + BALL_SZ / 2) - (s_cpu_y + PAD_H / 2);
            s_vyq = offset * 3;
            s_rally++;
        }
    }

    bx = s_ball_xq >> Q_SHIFT;
    if (bx < 0) {
        s_score_cpu++;
        if (s_score_cpu >= WIN_SCORE) {
            s_state = PONG_OVER;
        } else {
            reset_ball(1);
        }
    } else if (bx > FIELD_W - BALL_SZ) {
        s_score_you++;
        if (s_score_you >= WIN_SCORE) {
            s_state = PONG_OVER;
        } else {
            reset_ball(-1);
        }
    }

    refresh_sprites();
    if (s_rally != s_last_rally || s_score_you != s_last_score_you ||
        s_score_cpu != s_last_score_cpu || s_state != s_last_hud_state) {
        refresh_hud();
    }
}

static void pong_enter(lv_obj_t *viewport) {
    s_up_held = false;
    s_down_held = false;
    s_last_score_you = -1;
    s_last_score_cpu = -1;
    s_last_rally = -1;
    s_last_hud_state = (pong_state_t)-1;
    reset_match();

    lv_obj_t *hud = lv_obj_create(viewport);
    lv_obj_remove_style_all(hud);
    lv_obj_set_size(hud, FIELD_W, 24);
    lv_obj_align(hud, LV_ALIGN_TOP_MID, 0, 4);

    s_score_you_lbl = lv_label_create(hud);
    lv_obj_set_style_text_font(s_score_you_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_score_you_lbl, LV_ALIGN_LEFT_MID, 2, 0);

    s_rally_lbl = lv_label_create(hud);
    lv_obj_set_style_text_font(s_rally_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_rally_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_rally_lbl, LV_ALIGN_CENTER, 0, 0);

    s_score_cpu_lbl = lv_label_create(hud);
    lv_obj_set_style_text_font(s_score_cpu_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_score_cpu_lbl, LV_ALIGN_RIGHT_MID, -2, 0);

    lv_obj_t *field = ui_create_card(viewport, FIELD_W, FIELD_H, 12, 0);
    lv_obj_align(field, LV_ALIGN_TOP_MID, 0, 32);

    for (int i = 0; i < 6; i++) {
        lv_obj_t *dash = lv_obj_create(field);
        lv_obj_remove_style_all(dash);
        lv_obj_set_size(dash, 2, 16);
        lv_obj_set_style_bg_color(dash, ui_border_color(), 0);
        lv_obj_set_style_bg_opa(dash, LV_OPA_COVER, 0);
        lv_obj_set_pos(dash, (FIELD_W / 2) - 1, 14 + i * 27);
    }

    s_pad_you = lv_obj_create(field);
    lv_obj_remove_style_all(s_pad_you);
    lv_obj_set_size(s_pad_you, PAD_W, PAD_H);
    lv_obj_set_style_radius(s_pad_you, 3, 0);
    lv_obj_set_style_bg_color(s_pad_you, ui_accent_color(), 0);
    lv_obj_set_style_bg_opa(s_pad_you, LV_OPA_COVER, 0);
    lv_obj_set_pos(s_pad_you, 10, s_you_y);

    s_pad_cpu = lv_obj_create(field);
    lv_obj_remove_style_all(s_pad_cpu);
    lv_obj_set_size(s_pad_cpu, PAD_W, PAD_H);
    lv_obj_set_style_radius(s_pad_cpu, 3, 0);
    lv_obj_set_style_bg_color(s_pad_cpu, ui_red_color(), 0);
    lv_obj_set_style_bg_opa(s_pad_cpu, LV_OPA_COVER, 0);
    lv_obj_set_pos(s_pad_cpu, FIELD_W - 10 - PAD_W, s_cpu_y);

    s_ball = lv_obj_create(field);
    lv_obj_remove_style_all(s_ball);
    lv_obj_set_size(s_ball, BALL_SZ, BALL_SZ);
    lv_obj_set_style_radius(s_ball, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_ball, ui_text_color(), 0);
    lv_obj_set_style_bg_opa(s_ball, LV_OPA_COVER, 0);

    s_overlay_pill = ui_create_card(field, 126, 36, 10, 0);
    lv_obj_set_style_border_color(s_overlay_pill, ui_accent_color(), 0);
    lv_obj_center(s_overlay_pill);
    s_overlay_lbl = lv_label_create(s_overlay_pill);
    lv_obj_set_style_text_font(s_overlay_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_overlay_lbl, ui_text_color(), 0);
    lv_obj_center(s_overlay_lbl);

    refresh_hud_and_objs();
    s_timer = lv_timer_create(pong_step, 25, NULL);
    ui_shell_set_footer_hint(i18n_str(STR_HINT_PONG));
}

static void pong_exit(void) {
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_up_held = false;
    s_down_held = false;
    s_score_you_lbl = NULL;
    s_score_cpu_lbl = NULL;
    s_rally_lbl = NULL;
    s_pad_you = NULL;
    s_pad_cpu = NULL;
    s_ball = NULL;
    s_overlay_pill = NULL;
    s_overlay_lbl = NULL;
}

static void pong_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (btn == BSP_BTN_UP) {
        if (ev == BSP_BTN_PRESS) s_up_held = true;
        else if (ev == BSP_BTN_RELEASE) s_up_held = false;
        return;
    }
    if (btn == BSP_BTN_DOWN) {
        if (ev == BSP_BTN_PRESS) s_down_held = true;
        else if (ev == BSP_BTN_RELEASE) s_down_held = false;
        return;
    }
    if (btn == BSP_BTN_OK) {
        if (ev == BSP_BTN_DOUBLE) {
            reset_match();
            refresh_hud_and_objs();
        } else if (ev == BSP_BTN_CLICK) {
            if (s_state == PONG_OVER) {
                reset_match();
                s_state = PONG_PLAYING;
            } else if (s_state == PONG_PLAYING) {
                s_state = PONG_PAUSED;
            } else {
                s_state = PONG_PLAYING;
            }
            refresh_hud_and_objs();
        }
    }
}

static void pong_preview(char *buf, size_t len) {
    snprintf(buf, len, "%d : %d", s_score_you, s_score_cpu);
}

const ui_app_desc_t g_app_pong = {
    .id = "pong",
    .title_id = STR_APP_PONG,
    .subtitle_id = STR_SUB_PONG,
    .icon = LV_SYMBOL_PLAY,
    .badge_color = 0x22C55E,
    .enter = pong_enter,
    .exit = pong_exit,
    .on_key = pong_on_key,
    .on_tick = NULL,
    .preview = pong_preview,
};
