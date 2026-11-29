#include "ui_app.h"
#include "ui_theme.h"
#include "app_settings.h"
#include "bsp_audio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "i18n.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static const uint32_t PRESETS_SEC[] = {
    30U, 60U, 120U, 180U, 300U, 600U, 900U, 1500U, 1800U, 2700U, 3600U
};
#define PRESET_COUNT       ((int)(sizeof(PRESETS_SEC) / sizeof(PRESETS_SEC[0])))
#define PRESET_CUSTOM_IDX  PRESET_COUNT
#define PRESET_TOTAL_SLOTS (PRESET_COUNT + 1)

typedef enum {
    CD_EDIT_NONE = 0,
    CD_EDIT_MIN,
    CD_EDIT_SEC,
} cd_edit_t;

static const int16_t BEEP_LUT[64] = {
        0,   588,  1170,  1741,  2296,  2828,  3333,  3806,
     4242,  4638,  4988,  5291,  5543,  5741,  5884,  5971,
     6000,  5971,  5884,  5741,  5543,  5291,  4988,  4638,
     4242,  3806,  3333,  2828,  2296,  1741,  1170,   588,
        0,  -588, -1170, -1741, -2296, -2828, -3333, -3806,
    -4242, -4638, -4988, -5291, -5543, -5741, -5884, -5971,
    -6000, -5971, -5884, -5741, -5543, -5291, -4988, -4638,
    -4242, -3806, -3333, -2828, -2296, -1741, -1170,  -588,
};

static int s_preset_idx = 4; /* 5m default */
static uint32_t s_custom_sec = 450U; /* 07:30 default custom */
static cd_edit_t s_edit = CD_EDIT_NONE;
static int s_edit_min = 7;
static int s_edit_sec = 30;

static bool s_running = false;
static bool s_finished = false;
static uint32_t s_total_ms = 300U * 1000U;
static uint32_t s_rem_ms = 300U * 1000U;
static int64_t s_last_us = 0;

static TaskHandle_t s_alarm_task;
static SemaphoreHandle_t s_alarm_stopped;
static volatile bool s_alarm_cancel;

static lv_obj_t *s_arc;
static lv_obj_t *s_time_lbl;
static lv_obj_t *s_state_lbl;
static lv_obj_t *s_preset_lbl;
static lv_obj_t *s_edit_card;
static lv_obj_t *s_edit_min_box;
static lv_obj_t *s_edit_min_lbl;
static lv_obj_t *s_edit_sec_box;
static lv_obj_t *s_edit_sec_lbl;
static lv_timer_t *s_timer;

static uint32_t current_slot_sec(void) {
    if (s_preset_idx == PRESET_CUSTOM_IDX) {
        return s_custom_sec;
    }
    const int idx = (s_preset_idx >= 0 && s_preset_idx < PRESET_COUNT) ? s_preset_idx : 0;
    return PRESETS_SEC[idx];
}

static void alarm_task_fn(void *arg) {
    (void)arg;
    if (ui_is_audio_ready() && bsp_audio_set_format(16000U, 16, 1) == ESP_OK) {
        bsp_audio_set_volume(app_settings_get()->volume_pct);
        int16_t *buf = malloc(512U * sizeof(int16_t));
        if (buf) {
            const uint32_t phase_step = (uint32_t)(((uint64_t)880U << 22) / 16000U);
            for (int beep = 0; beep < 3 && !s_alarm_cancel; beep++) {
                uint32_t phase = 0;
                uint32_t rem = 1920U; /* 120ms tone */
                while (rem > 0 && !s_alarm_cancel) {
                    uint32_t n = rem > 512U ? 512U : rem;
                    for (uint32_t i = 0; i < n; i++) {
                        buf[i] = BEEP_LUT[(phase >> 16) & 63U];
                        phase += phase_step;
                    }
                    if (bsp_audio_write(buf, n * sizeof(int16_t)) != ESP_OK) break;
                    rem -= n;
                }
                if (beep < 2 && !s_alarm_cancel) {
                    vTaskDelay(pdMS_TO_TICKS(140));
                }
            }
            free(buf);
        }
    }
    xSemaphoreGive(s_alarm_stopped);
    for (;;) vTaskSuspend(NULL);
}

static void stop_alarm_task(void) {
    if (s_alarm_task) {
        s_alarm_cancel = true;
        if (s_alarm_stopped && xSemaphoreTake(s_alarm_stopped, pdMS_TO_TICKS(1200)) == pdTRUE) {
            vTaskDelete(s_alarm_task);
            s_alarm_task = NULL;
            vSemaphoreDelete(s_alarm_stopped);
            s_alarm_stopped = NULL;
        }
    } else if (s_alarm_stopped) {
        vSemaphoreDelete(s_alarm_stopped);
        s_alarm_stopped = NULL;
    }
}

static void trigger_alarm(void) {
    stop_alarm_task();
    if (!ui_is_audio_ready()) return;
    s_alarm_cancel = false;
    s_alarm_stopped = xSemaphoreCreateBinary();
    if (!s_alarm_stopped ||
        xTaskCreate(alarm_task_fn, "cd_alarm", 3072, NULL, 4, &s_alarm_task) != pdPASS) {
        if (s_alarm_stopped) {
            vSemaphoreDelete(s_alarm_stopped);
            s_alarm_stopped = NULL;
        }
        s_alarm_task = NULL;
    }
}

static void refresh_ui(void) {
    const uint32_t disp_sec = (s_rem_ms + 999U) / 1000U;
    const uint32_t mm = disp_sec / 60U;
    const uint32_t ss = disp_sec % 60U;

    if (s_time_lbl) {
        lv_label_set_text_fmt(s_time_lbl, "%02lu:%02lu",
                              (unsigned long)mm, (unsigned long)ss);
    }

    lv_color_t col = ui_accent_color();
    const char *st = i18n_str(STR_CD_READY);
    if (s_finished) {
        col = ui_red_color();
        st = i18n_str(STR_CD_TIMEUP);
    } else if (s_running) {
        col = ui_green_color();
        st = i18n_str(STR_CD_RUNNING);
    } else if (s_rem_ms < s_total_ms) {
        col = ui_amber_color();
        st = i18n_str(STR_CD_PAUSED);
    }

    if (s_arc) {
        const int32_t val = s_total_ms > 0 ? (int32_t)((s_rem_ms * 1000U) / s_total_ms) : 0;
        lv_arc_set_value(s_arc, val);
        lv_obj_set_style_arc_color(s_arc, col, LV_PART_INDICATOR);
    }
    if (s_state_lbl) {
        lv_label_set_text(s_state_lbl, st);
        lv_obj_set_style_text_color(s_state_lbl, col, 0);
    }
    if (s_preset_lbl) {
        if (s_preset_idx == PRESET_CUSTOM_IDX) {
            lv_label_set_text_fmt(s_preset_lbl, "%s · %02lu:%02lu",
                                  i18n_str(STR_CD_CUSTOM),
                                  (unsigned long)(s_custom_sec / 60U),
                                  (unsigned long)(s_custom_sec % 60U));
            lv_obj_set_style_text_color(s_preset_lbl, ui_accent_color(), 0);
        } else {
            const uint32_t sec = current_slot_sec();
            if (sec < 60U) {
                lv_label_set_text_fmt(s_preset_lbl, "%s %d/%d · %lus",
                                      i18n_str(STR_CD_PRESETS),
                                      s_preset_idx + 1, PRESET_COUNT,
                                      (unsigned long)sec);
            } else {
                lv_label_set_text_fmt(s_preset_lbl, "%s %d/%d · %lum",
                                      i18n_str(STR_CD_PRESETS),
                                      s_preset_idx + 1, PRESET_COUNT,
                                      (unsigned long)(sec / 60U));
            }
            lv_obj_set_style_text_color(s_preset_lbl, ui_text_body_color(), 0);
        }
    }
}

static void refresh_custom_modal(void) {
    if (!s_edit_card) return;
    if (s_edit == CD_EDIT_NONE) {
        lv_obj_set_hidden(s_edit_card, true);
        ui_shell_set_footer_hint(i18n_str(STR_HINT_COUNTDOWN));
        return;
    }

    const lv_color_t accent = ui_accent_color();
    const lv_color_t tint = ui_accent_tint_color();
    const bool edit_min = (s_edit == CD_EDIT_MIN);

    lv_obj_set_hidden(s_edit_card, false);
    if (s_edit_min_box && s_edit_min_lbl) {
        lv_obj_set_style_bg_color(s_edit_min_box, edit_min ? tint : ui_card_color(), 0);
        lv_obj_set_style_border_color(s_edit_min_box, edit_min ? accent : ui_border_color(), 0);
        lv_label_set_text_fmt(s_edit_min_lbl, "%02d", s_edit_min);
        lv_obj_set_style_text_color(s_edit_min_lbl, edit_min ? accent : ui_text_color(), 0);
    }
    if (s_edit_sec_box && s_edit_sec_lbl) {
        lv_obj_set_style_bg_color(s_edit_sec_box, !edit_min ? tint : ui_card_color(), 0);
        lv_obj_set_style_border_color(s_edit_sec_box, !edit_min ? accent : ui_border_color(), 0);
        lv_label_set_text_fmt(s_edit_sec_lbl, "%02d", s_edit_sec);
        lv_obj_set_style_text_color(s_edit_sec_lbl, !edit_min ? accent : ui_text_color(), 0);
    }
    ui_shell_set_footer_hint(i18n_str(STR_CD_CUSTOM_HINT));
}

static void cd_timer_cb(lv_timer_t *t) {
    (void)t;
    if (!s_running) return;
    const int64_t now = esp_timer_get_time();
    const int64_t dt_ms = (now - s_last_us) / 1000LL;
    s_last_us = now;
    if (dt_ms <= 0) return;

    if ((uint64_t)dt_ms >= s_rem_ms) {
        s_rem_ms = 0;
        s_running = false;
        s_finished = true;
        if (s_timer) {
            lv_timer_delete(s_timer);
            s_timer = NULL;
        }
        trigger_alarm();
    } else {
        s_rem_ms -= (uint32_t)dt_ms;
    }
    refresh_ui();
}

static void countdown_enter(lv_obj_t *viewport) {
    s_edit = CD_EDIT_NONE;

    s_arc = lv_arc_create(viewport);
    lv_obj_set_size(s_arc, 154, 154);
    lv_arc_set_rotation(s_arc, 270);
    lv_arc_set_bg_angles(s_arc, 0, 360);
    lv_arc_set_range(s_arc, 0, 1000);
    lv_obj_remove_style(s_arc, NULL, LV_PART_KNOB);
    lv_obj_set_clickable(s_arc, false);
    lv_obj_set_style_arc_width(s_arc, 10, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_arc, ui_track_color(), LV_PART_MAIN);
    lv_obj_align(s_arc, LV_ALIGN_TOP_MID, 0, 14);

    s_time_lbl = lv_label_create(s_arc);
    lv_obj_set_style_text_font(s_time_lbl, &font_sarasa_28, 0);
    lv_obj_set_style_text_color(s_time_lbl, ui_text_color(), 0);
    lv_obj_align(s_time_lbl, LV_ALIGN_CENTER, 0, -8);

    s_state_lbl = lv_label_create(s_arc);
    lv_obj_set_style_text_font(s_state_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_state_lbl, LV_ALIGN_CENTER, 0, 20);

    lv_obj_t *pill = ui_create_card(viewport, 198, 38, 10, 0);
    lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, 184);
    s_preset_lbl = lv_label_create(pill);
    lv_obj_set_style_text_font(s_preset_lbl, &font_sarasa_14, 0);
    lv_obj_center(s_preset_lbl);

    /* Custom Timer Modal Overlay */
    s_edit_card = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_edit_card);
    lv_obj_set_size(s_edit_card, 204, 132);
    lv_obj_set_style_radius(s_edit_card, 14, 0);
    lv_obj_set_style_bg_color(s_edit_card, ui_card_sel_color(), 0);
    lv_obj_set_style_bg_opa(s_edit_card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_edit_card, 2, 0);
    lv_obj_set_style_border_color(s_edit_card, ui_accent_color(), 0);
    lv_obj_set_style_pad_all(s_edit_card, 10, 0);
    lv_obj_align(s_edit_card, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_scrollable(s_edit_card, false);
    lv_obj_set_hidden(s_edit_card, true);

    lv_obj_t *etitle = lv_label_create(s_edit_card);
    lv_label_set_text(etitle, i18n_str(STR_CD_CUSTOM_TITLE));
    lv_obj_set_style_text_font(etitle, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(etitle, ui_text_color(), 0);
    lv_obj_align(etitle, LV_ALIGN_TOP_MID, 0, 0);

    s_edit_min_box = lv_obj_create(s_edit_card);
    lv_obj_remove_style_all(s_edit_min_box);
    lv_obj_set_size(s_edit_min_box, 76, 48);
    lv_obj_set_style_radius(s_edit_min_box, 10, 0);
    lv_obj_set_style_bg_opa(s_edit_min_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_edit_min_box, 2, 0);
    lv_obj_align(s_edit_min_box, LV_ALIGN_LEFT_MID, 6, 4);
    lv_obj_set_scrollable(s_edit_min_box, false);

    s_edit_min_lbl = lv_label_create(s_edit_min_box);
    lv_obj_set_style_text_font(s_edit_min_lbl, &font_sarasa_28, 0);
    lv_obj_center(s_edit_min_lbl);

    lv_obj_t *colon = lv_label_create(s_edit_card);
    lv_label_set_text(colon, ":");
    lv_obj_set_style_text_font(colon, &font_sarasa_28, 0);
    lv_obj_set_style_text_color(colon, ui_text_sub_color(), 0);
    lv_obj_align(colon, LV_ALIGN_CENTER, 0, 2);

    s_edit_sec_box = lv_obj_create(s_edit_card);
    lv_obj_remove_style_all(s_edit_sec_box);
    lv_obj_set_size(s_edit_sec_box, 76, 48);
    lv_obj_set_style_radius(s_edit_sec_box, 10, 0);
    lv_obj_set_style_bg_opa(s_edit_sec_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_edit_sec_box, 2, 0);
    lv_obj_align(s_edit_sec_box, LV_ALIGN_RIGHT_MID, -6, 4);
    lv_obj_set_scrollable(s_edit_sec_box, false);

    s_edit_sec_lbl = lv_label_create(s_edit_sec_box);
    lv_obj_set_style_text_font(s_edit_sec_lbl, &font_sarasa_28, 0);
    lv_obj_center(s_edit_sec_lbl);

    lv_obj_t *ehint = lv_label_create(s_edit_card);
    lv_label_set_text(ehint, i18n_str(STR_CD_CUSTOM_HINT));
    lv_obj_set_style_text_font(ehint, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(ehint, ui_text_sub_color(), 0);
    lv_obj_align(ehint, LV_ALIGN_BOTTOM_MID, 0, 0);

    refresh_ui();
    refresh_custom_modal();
    if (s_running) {
        s_last_us = esp_timer_get_time();
        s_timer = lv_timer_create(cd_timer_cb, 100, NULL);
    }
}

static void countdown_exit(void) {
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    stop_alarm_task();
    s_edit = CD_EDIT_NONE;
    s_arc = NULL;
    s_time_lbl = NULL;
    s_state_lbl = NULL;
    s_preset_lbl = NULL;
    s_edit_card = NULL;
    s_edit_min_box = NULL;
    s_edit_min_lbl = NULL;
    s_edit_sec_box = NULL;
    s_edit_sec_lbl = NULL;
}

static void reset_to_preset(void) {
    s_running = false;
    s_finished = false;
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    stop_alarm_task();
    s_total_ms = current_slot_sec() * 1000U;
    s_rem_ms = s_total_ms;
    refresh_ui();
}

static void adjust_custom(int delta) {
    if (s_edit == CD_EDIT_MIN) {
        int m = (s_edit_min + delta) % 100;
        if (m < 0) m += 100;
        s_edit_min = m;
    } else if (s_edit == CD_EDIT_SEC) {
        int s = (s_edit_sec + delta) % 60;
        if (s < 0) s += 60;
        s_edit_sec = s;
    }
    refresh_custom_modal();
}

static void commit_custom(void) {
    uint32_t sec = (uint32_t)s_edit_min * 60U + (uint32_t)s_edit_sec;
    if (sec < 5U) sec = 5U;
    if (sec > 5999U) sec = 5999U;
    s_custom_sec = sec;
    s_preset_idx = PRESET_CUSTOM_IDX;
    s_edit = CD_EDIT_NONE;
    refresh_custom_modal();
    reset_to_preset();
}

static void countdown_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (s_edit != CD_EDIT_NONE) {
        if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
            commit_custom();
            return;
        }
        if (ev == BSP_BTN_LONG && (btn == BSP_BTN_UP || btn == BSP_BTN_DOWN)) {
            adjust_custom(btn == BSP_BTN_UP ? 10 : -10);
            return;
        }
        if (ev != BSP_BTN_CLICK) return;

        if (btn == BSP_BTN_UP) {
            adjust_custom(1);
        } else if (btn == BSP_BTN_DOWN) {
            adjust_custom(-1);
        } else if (btn == BSP_BTN_OK) {
            if (s_edit == CD_EDIT_MIN) {
                s_edit = CD_EDIT_SEC;
                refresh_custom_modal();
            } else {
                commit_custom();
            }
        }
        return;
    }

    if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
        if (s_running || (s_rem_ms < s_total_ms && !s_finished)) {
            reset_to_preset();
        } else {
            const uint32_t cur = current_slot_sec();
            s_edit_min = (int)(cur / 60U);
            if (s_edit_min > 99) s_edit_min = 99;
            s_edit_sec = (int)(cur % 60U);
            s_edit = CD_EDIT_MIN;
            refresh_custom_modal();
        }
        return;
    }
    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP && !s_running) {
        s_preset_idx = (s_preset_idx - 1 + PRESET_TOTAL_SLOTS) % PRESET_TOTAL_SLOTS;
        reset_to_preset();
    } else if (btn == BSP_BTN_DOWN && !s_running) {
        s_preset_idx = (s_preset_idx + 1) % PRESET_TOTAL_SLOTS;
        reset_to_preset();
    } else if (btn == BSP_BTN_OK) {
        if (s_finished) {
            reset_to_preset();
        } else if (s_running) {
            cd_timer_cb(NULL);
            s_running = false;
            if (s_timer) {
                lv_timer_delete(s_timer);
                s_timer = NULL;
            }
            refresh_ui();
        } else {
            s_running = true;
            s_last_us = esp_timer_get_time();
            if (!s_timer) {
                s_timer = lv_timer_create(cd_timer_cb, 100, NULL);
            }
            refresh_ui();
        }
    }
}

static bool countdown_on_back(void) {
    if (s_edit != CD_EDIT_NONE) {
        s_edit = CD_EDIT_NONE;
        refresh_custom_modal();
        return true;
    }
    return false;
}

static void countdown_preview(char *buf, size_t len) {
    const uint32_t disp_sec = (s_rem_ms + 999U) / 1000U;
    snprintf(buf, len, "%02lu:%02lu",
             (unsigned long)(disp_sec / 60U), (unsigned long)(disp_sec % 60U));
}

const ui_app_desc_t g_app_countdown = {
    .id = "countdown",
    .title_id = STR_APP_COUNTDOWN,
    .subtitle_id = STR_SUB_COUNTDOWN,
    .icon = LV_SYMBOL_BELL,
    .badge_color = 0xF97316,
    .enter = countdown_enter,
    .exit = countdown_exit,
    .on_key = countdown_on_key,
    .on_tick = NULL,
    .preview = countdown_preview,
    .on_back = countdown_on_back,
};
