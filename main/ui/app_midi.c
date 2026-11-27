#include "ui_app.h"
#include "ui_theme.h"
#include "app_settings.h"
#include "bsp_audio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "i18n.h"
#include "midi_synth.h"
#include "midi_tracks.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "app_midi";

#define MIDI_CHUNK_FRAMES  256U
#define MIDI_STOP_MS       1500U
#define MIDI_BAR_COUNT     MIDI_SYNTH_VIS_BANDS
#define MIDI_PROG_W        184
#define MIDI_MAX_ROWS      16

typedef enum {
    MIDI_CMD_NONE = 0,
    MIDI_CMD_PLAY_TRACK,
    MIDI_CMD_TOGGLE_PAUSE,
    MIDI_CMD_STOP,
} midi_cmd_type_t;

typedef enum {
    MIDI_PLAY_IDLE = 0,
    MIDI_PLAY_RUNNING,
    MIDI_PLAY_PAUSED,
    MIDI_PLAY_ERR,
} midi_play_state_t;

typedef struct {
    midi_play_state_t state;
    int loaded_track;
    uint32_t pos_ms;
    uint32_t total_ms;
    uint8_t bands[MIDI_BAR_COUNT];
    char err_msg[24];
} midi_ui_snap_t;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static midi_ui_snap_t s_snap;
static midi_cmd_type_t s_pending_cmd = MIDI_CMD_NONE;
static int s_pending_track = 0;

static TaskHandle_t s_task = NULL;
static SemaphoreHandle_t s_stopped = NULL;
static volatile bool s_cancel = false;

static int s_sel_idx = 0;
static bool s_vol_edit = false;
static uint8_t s_bar_smooth[MIDI_BAR_COUNT];
static int s_last_loaded = -1;
static midi_play_state_t s_last_state = MIDI_PLAY_IDLE;
static int s_last_show_idx = -1;
static int32_t s_last_pos_sec = -1;
static int32_t s_last_total_sec = -1;
static int32_t s_last_prog_w = -1;
static int32_t s_last_bar_h[MIDI_BAR_COUNT];
static int s_last_active_vis = -1;
static char s_last_state_str[24];

static lv_obj_t *s_state_lbl = NULL;
static lv_obj_t *s_vol_pill = NULL;
static lv_obj_t *s_vol_lbl = NULL;
static lv_obj_t *s_idx_lbl = NULL;
static lv_obj_t *s_title_lbl = NULL;
static lv_obj_t *s_bars[MIDI_BAR_COUNT];
static lv_obj_t *s_prog_fill = NULL;
static lv_obj_t *s_elapsed_lbl = NULL;
static lv_obj_t *s_total_lbl = NULL;
static lv_obj_t *s_list = NULL;
static lv_obj_t *s_rows[MIDI_MAX_ROWS];
static lv_obj_t *s_row_icons[MIDI_MAX_ROWS];
static lv_obj_t *s_row_titles[MIDI_MAX_ROWS];
static lv_timer_t *s_ui_timer = NULL;

static void fmt_mmss(uint32_t ms, char *buf, size_t len) {
    const uint32_t sec = ms / 1000U;
    snprintf(buf, len, "%02lu:%02lu",
             (unsigned long)(sec / 60U), (unsigned long)(sec % 60U));
}

static void set_snap_state(midi_play_state_t st, int loaded_track,
                           uint32_t pos_ms, uint32_t total_ms,
                           const uint8_t *bands, const char *err_msg) {
    taskENTER_CRITICAL(&s_mux);
    s_snap.state = st;
    s_snap.loaded_track = loaded_track;
    s_snap.pos_ms = pos_ms;
    s_snap.total_ms = total_ms;
    if (bands) {
        memcpy(s_snap.bands, bands, sizeof(s_snap.bands));
    } else {
        memset(s_snap.bands, 0, sizeof(s_snap.bands));
    }
    if (err_msg) {
        snprintf(s_snap.err_msg, sizeof(s_snap.err_msg), "%s", err_msg);
    } else {
        s_snap.err_msg[0] = '\0';
    }
    taskEXIT_CRITICAL(&s_mux);
}

static void send_worker_cmd(midi_cmd_type_t cmd, int track) {
    taskENTER_CRITICAL(&s_mux);
    s_pending_cmd = cmd;
    s_pending_track = track;
    taskEXIT_CRITICAL(&s_mux);
    if (s_task) {
        xTaskNotify(s_task, 1U, eSetBits);
    }
}

static bool write_fade_silence(int16_t *pcm, size_t frames, bool fade_last) {
    if (fade_last) {
        for (size_t i = 0; i < frames; i++) {
            const int32_t rem = (int32_t)(frames - i);
            pcm[i] = (int16_t)(((int32_t)pcm[i] * rem) / (int32_t)frames);
        }
        if (bsp_audio_write(pcm, frames * sizeof(int16_t)) != ESP_OK) return false;
    }
    memset(pcm, 0, frames * sizeof(int16_t));
    (void)bsp_audio_write(pcm, frames * sizeof(int16_t));
    return true;
}

static void midi_worker(void *arg) {
    (void)arg;
    midi_synth_t *synth = calloc(1, sizeof(midi_synth_t));
    int16_t *pcm = malloc(MIDI_CHUNK_FRAMES * sizeof(int16_t));
    if (!synth || !pcm) {
        ESP_LOGE(TAG, "Failed to allocate synth (%zu B) or PCM buffer", sizeof(midi_synth_t));
        set_snap_state(MIDI_PLAY_ERR, -1, 0U, 0U, NULL, "NO MEMORY");
        free(synth);
        free(pcm);
        xSemaphoreGive(s_stopped);
        for (;;) vTaskSuspend(NULL);
    }

    bool audio_configured = false;
    bool playing = false;
    bool wrote_pcm = false;
    int cur_track = -1;
    uint32_t blocks_since_log = 0;
    uint32_t max_render_us = 0;

    for (;;) {
        if (!playing) {
            uint32_t bits = 0;
            (void)xTaskNotifyWait(0U, UINT32_MAX, &bits, portMAX_DELAY);
        } else {
            uint32_t bits = 0;
            (void)xTaskNotifyWait(0U, UINT32_MAX, &bits, 0U);
        }

        if (s_cancel) break;

        midi_cmd_type_t cmd = MIDI_CMD_NONE;
        int req_track = 0;
        taskENTER_CRITICAL(&s_mux);
        cmd = s_pending_cmd;
        req_track = s_pending_track;
        s_pending_cmd = MIDI_CMD_NONE;
        taskEXIT_CRITICAL(&s_mux);

        if (cmd == MIDI_CMD_STOP) {
            break;
        } else if (cmd == MIDI_CMD_PLAY_TRACK) {
            if (req_track >= 0 && req_track < (int)g_midi_track_count) {
                if (playing && wrote_pcm) {
                    (void)write_fade_silence(pcm, MIDI_CHUNK_FRAMES, true);
                    wrote_pcm = false;
                }
                const midi_track_info_t *info = &g_midi_tracks[req_track];
                if (midi_synth_load(synth, info->data, info->size, info->duration_ms)) {
                    cur_track = req_track;
                    playing = true;
                    blocks_since_log = 0;
                    max_render_us = 0;
                } else {
                    playing = false;
                    set_snap_state(MIDI_PLAY_ERR, cur_track, 0U, 0U, NULL, "MIDI ERR");
                    continue;
                }
            }
        } else if (cmd == MIDI_CMD_TOGGLE_PAUSE) {
            if (playing) {
                playing = false;
                if (wrote_pcm) {
                    (void)write_fade_silence(pcm, MIDI_CHUNK_FRAMES, true);
                    wrote_pcm = false;
                }
                set_snap_state(MIDI_PLAY_PAUSED, cur_track,
                               (uint32_t)((synth->rendered_frames * 1000ULL) / MIDI_SYNTH_SAMPLE_HZ),
                               synth->total_ms, NULL, NULL);
            } else if (cur_track >= 0) {
                playing = true;
            }
        }

        if (!playing || s_cancel) continue;

        if (!audio_configured) {
            if (bsp_audio_set_format(MIDI_SYNTH_SAMPLE_HZ, 16, 1) != ESP_OK) {
                playing = false;
                set_snap_state(MIDI_PLAY_ERR, cur_track, 0U, 0U, NULL, "FORMAT ERR");
                continue;
            }
            bsp_audio_set_volume(app_settings_get()->volume_pct);
            audio_configured = true;
        }

        midi_synth_status_t st;
        const int64_t t0 = esp_timer_get_time();
        (void)midi_synth_render(synth, pcm, MIDI_CHUNK_FRAMES, &st);
        const uint32_t render_us = (uint32_t)(esp_timer_get_time() - t0);
        if (render_us > max_render_us) max_render_us = render_us;
        if (render_us > 10000U) {
            vTaskDelay(1);
        }

        if (bsp_audio_write(pcm, MIDI_CHUNK_FRAMES * sizeof(int16_t)) != ESP_OK) {
            playing = false;
            wrote_pcm = false;
            set_snap_state(MIDI_PLAY_ERR, cur_track, st.pos_ms, st.total_ms, NULL, "I2S WRITE ERR");
            continue;
        }
        wrote_pcm = true;

        blocks_since_log++;
        if (blocks_since_log >= 430U) { /* ~5s at 22050 Hz / 256 frames */
            blocks_since_log = 0;
            ESP_LOGI(TAG, "play tr=%d pos=%lu/%lums voices=%u max_render=%luus heap=%lu hwm=%u",
                     cur_track, (unsigned long)st.pos_ms, (unsigned long)st.total_ms,
                     (unsigned)st.active_voices, (unsigned long)max_render_us,
                     (unsigned long)esp_get_free_heap_size(),
                     (unsigned)uxTaskGetStackHighWaterMark(NULL));
            max_render_us = 0;
        }

        if (st.finished) {
            cur_track = (cur_track + 1) % (int)g_midi_track_count;
            const midi_track_info_t *next = &g_midi_tracks[cur_track];
            if (midi_synth_load(synth, next->data, next->size, next->duration_ms)) {
                set_snap_state(MIDI_PLAY_RUNNING, cur_track, 0U, next->duration_ms, st.bands, NULL);
            } else {
                playing = false;
                set_snap_state(MIDI_PLAY_ERR, cur_track, 0U, 0U, NULL, "MIDI ERR");
            }
        } else {
            set_snap_state(MIDI_PLAY_RUNNING, cur_track, st.pos_ms, st.total_ms, st.bands, NULL);
        }
    }

    if (audio_configured && wrote_pcm) {
        (void)write_fade_silence(pcm, MIDI_CHUNK_FRAMES, true);
    }

    free(pcm);
    free(synth);
    xSemaphoreGive(s_stopped);
    for (;;) vTaskSuspend(NULL);
}

static void refresh_vol_pill(void) {
    if (!s_vol_pill || !s_vol_lbl) return;
    const lv_color_t accent = ui_accent_color();
    const uint8_t vol = app_settings_get()->volume_pct;
    lv_label_set_text_fmt(s_vol_lbl, s_vol_edit ? "%s %u%%*" : "%s %u%%",
                          i18n_str(STR_HOME_VOL), (unsigned)vol);
    lv_obj_set_style_bg_color(s_vol_pill,
                              s_vol_edit ? ui_accent_tint_color() : ui_card_sel_color(), 0);
    lv_obj_set_style_border_color(s_vol_pill,
                                  s_vol_edit ? accent : ui_border_color(), 0);
    lv_obj_set_style_text_color(s_vol_lbl,
                                s_vol_edit ? accent : ui_text_sub_color(), 0);
}

static void refresh_playlist(int loaded_track, midi_play_state_t st, bool scroll_to_sel) {
    const lv_color_t accent = ui_accent_color();
    const int n = (int)g_midi_track_count;
    for (int i = 0; i < n && i < MIDI_MAX_ROWS; i++) {
        if (!s_rows[i]) continue;
        const bool sel = (i == s_sel_idx);
        const bool is_loaded = (i == loaded_track);
        const bool is_playing = is_loaded && (st == MIDI_PLAY_RUNNING);

        lv_obj_set_style_bg_color(s_rows[i], sel ? ui_card_sel_color() : ui_card_color(), 0);
        lv_obj_set_style_border_color(s_rows[i], sel ? accent : ui_border_color(), 0);

        if (s_row_icons[i]) {
            lv_label_set_text(s_row_icons[i], is_playing ? "▶" : "♪");
            lv_obj_set_style_text_color(
                s_row_icons[i],
                is_loaded ? accent : (sel ? ui_text_color() : ui_text_dim_color()), 0);
        }
        if (s_row_titles[i]) {
            lv_obj_set_style_text_color(
                s_row_titles[i],
                sel ? ui_text_color() : (is_loaded ? accent : ui_text_body_color()), 0);
        }
    }

    if (scroll_to_sel && s_list && s_sel_idx >= 0 && s_sel_idx < n && s_rows[s_sel_idx]) {
        lv_obj_scroll_to_view(s_rows[s_sel_idx], LV_ANIM_ON);
    }
}

static void midi_ui_timer_cb(lv_timer_t *timer) {
    (void)timer;
    midi_ui_snap_t snap;
    taskENTER_CRITICAL(&s_mux);
    snap = s_snap;
    taskEXIT_CRITICAL(&s_mux);

    const lv_color_t accent = ui_accent_color();
    const int show_idx = (snap.loaded_track >= 0 && snap.loaded_track < (int)g_midi_track_count)
                             ? snap.loaded_track
                             : s_sel_idx;
    const midi_track_info_t *info = &g_midi_tracks[show_idx];

    if (s_state_lbl) {
        const char *st_str = i18n_str(STR_MIDI_READY);
        lv_color_t st_col = ui_text_sub_color();
        if (!ui_is_audio_ready()) {
            st_str = i18n_str(STR_REC_AUDIO_NA);
            st_col = ui_red_color();
        } else if (snap.state == MIDI_PLAY_RUNNING) {
            st_str = i18n_str(STR_MIDI_PLAYING);
            st_col = accent;
        } else if (snap.state == MIDI_PLAY_PAUSED) {
            st_str = i18n_str(STR_MIDI_PAUSED);
            st_col = ui_amber_color();
        } else if (snap.state == MIDI_PLAY_ERR) {
            st_str = snap.err_msg[0] ? snap.err_msg : "ERR";
            st_col = ui_red_color();
        }
        if (strcmp(s_last_state_str, st_str) != 0 || snap.state != s_last_state) {
            snprintf(s_last_state_str, sizeof(s_last_state_str), "%s", st_str);
            lv_label_set_text(s_state_lbl, st_str);
            lv_obj_set_style_text_color(s_state_lbl, st_col, 0);
        }
    }

    if (show_idx != s_last_show_idx) {
        s_last_show_idx = show_idx;
        if (s_idx_lbl) {
            lv_label_set_text_fmt(s_idx_lbl, "%d/%d", show_idx + 1, (int)g_midi_track_count);
        }
        if (s_title_lbl) {
            lv_label_set_text(s_title_lbl, info->title);
        }
    }

    const uint32_t total_ms = snap.total_ms > 0U ? snap.total_ms : info->duration_ms;
    const uint32_t pos_ms = (snap.loaded_track >= 0) ? snap.pos_ms : 0U;
    if (s_prog_fill) {
        int32_t w = 0;
        if (total_ms > 0U) {
            w = (int32_t)(((uint64_t)pos_ms * (uint64_t)MIDI_PROG_W) / (uint64_t)total_ms);
            if (w > MIDI_PROG_W) w = MIDI_PROG_W;
        }
        if (w != s_last_prog_w) {
            s_last_prog_w = w;
            lv_obj_set_width(s_prog_fill, w);
            lv_obj_set_style_bg_color(s_prog_fill, accent, 0);
        }
    }

    const int32_t pos_sec = (int32_t)(pos_ms / 1000U);
    const int32_t total_sec = (int32_t)(total_ms / 1000U);
    if (s_elapsed_lbl && pos_sec != s_last_pos_sec) {
        s_last_pos_sec = pos_sec;
        char ebuf[12];
        fmt_mmss(pos_ms, ebuf, sizeof(ebuf));
        lv_label_set_text(s_elapsed_lbl, ebuf);
    }
    if (s_total_lbl && total_sec != s_last_total_sec) {
        s_last_total_sec = total_sec;
        char tbuf[12];
        fmt_mmss(total_ms, tbuf, sizeof(tbuf));
        lv_label_set_text(s_total_lbl, tbuf);
    }

    const int active_vis = (snap.state == MIDI_PLAY_RUNNING) ? 1 : 0;
    const bool vis_mode_changed = (active_vis != s_last_active_vis);
    s_last_active_vis = active_vis;

    for (int i = 0; i < (int)MIDI_BAR_COUNT; i++) {
        if (active_vis) {
            const uint8_t target = snap.bands[i] < 8U ? 8U : snap.bands[i];
            if (target >= s_bar_smooth[i]) {
                s_bar_smooth[i] = target;
            } else {
                s_bar_smooth[i] = s_bar_smooth[i] > 10U ? (uint8_t)(s_bar_smooth[i] - 10U) : 6U;
            }
        } else {
            s_bar_smooth[i] = s_bar_smooth[i] > 10U ? (uint8_t)(s_bar_smooth[i] - 8U) : 4U;
        }
        if (s_bars[i]) {
            const int32_t h = 3 + ((int32_t)s_bar_smooth[i] * 23) / 100;
            if (h != s_last_bar_h[i]) {
                s_last_bar_h[i] = h;
                lv_obj_set_height(s_bars[i], h);
            }
            if (vis_mode_changed) {
                lv_obj_set_style_bg_color(
                    s_bars[i],
                    active_vis ? accent : ui_track_color(), 0);
            }
        }
    }

    if (snap.loaded_track != s_last_loaded || snap.state != s_last_state) {
        s_last_loaded = snap.loaded_track;
        s_last_state = snap.state;
        refresh_playlist(snap.loaded_track, snap.state, false);
    }
}

static void midi_enter(lv_obj_t *viewport) {
    if (s_sel_idx < 0 || s_sel_idx >= (int)g_midi_track_count) {
        s_sel_idx = 0;
    }
    s_vol_edit = false;
    s_pending_cmd = MIDI_CMD_NONE;
    s_last_loaded = -2;
    s_last_state = MIDI_PLAY_IDLE;
    s_last_show_idx = -1;
    s_last_pos_sec = -1;
    s_last_total_sec = -1;
    s_last_prog_w = -1;
    s_last_active_vis = -1;
    s_last_state_str[0] = '\0';
    for (int i = 0; i < (int)MIDI_BAR_COUNT; i++) s_last_bar_h[i] = -1;
    memset(s_bar_smooth, 4, sizeof(s_bar_smooth));
    set_snap_state(ui_is_audio_ready() ? MIDI_PLAY_IDLE : MIDI_PLAY_ERR,
                   -1, 0U, g_midi_tracks[s_sel_idx].duration_ms, NULL,
                   ui_is_audio_ready() ? NULL : i18n_str(STR_REC_AUDIO_NA));

    /* Top Hero Card (206x116) */
    lv_obj_t *hero = ui_create_card(viewport, 206, 116, 14, 10);
    lv_obj_align(hero, LV_ALIGN_TOP_MID, 0, 6);

    s_state_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_state_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_state_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    s_idx_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_idx_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_idx_lbl, ui_text_dim_color(), 0);
    lv_obj_align(s_idx_lbl, LV_ALIGN_TOP_RIGHT, 0, 0);

    s_vol_pill = lv_obj_create(hero);
    lv_obj_remove_style_all(s_vol_pill);
    lv_obj_set_size(s_vol_pill, LV_SIZE_CONTENT, 18);
    lv_obj_set_style_radius(s_vol_pill, 6, 0);
    lv_obj_set_style_bg_opa(s_vol_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_vol_pill, 1, 0);
    lv_obj_set_style_pad_hor(s_vol_pill, 6, 0);
    lv_obj_align(s_vol_pill, LV_ALIGN_TOP_RIGHT, -32, -1);

    s_vol_lbl = lv_label_create(s_vol_pill);
    lv_obj_set_style_text_font(s_vol_lbl, &font_sarasa_14, 0);
    lv_obj_center(s_vol_lbl);

    s_title_lbl = lv_label_create(hero);
    lv_obj_set_width(s_title_lbl, MIDI_PROG_W);
    lv_label_set_long_mode(s_title_lbl, LV_LABEL_LONG_DOT);
    lv_label_set_text(s_title_lbl, g_midi_tracks[s_sel_idx].title);
    lv_obj_set_style_text_font(s_title_lbl, &font_sarasa_18, 0);
    lv_obj_set_style_text_color(s_title_lbl, ui_text_color(), 0);
    lv_obj_align(s_title_lbl, LV_ALIGN_TOP_LEFT, 0, 18);

    lv_obj_t *wave_box = lv_obj_create(hero);
    lv_obj_remove_style_all(wave_box);
    lv_obj_set_size(wave_box, MIDI_PROG_W, 26);
    lv_obj_set_flex_flow(wave_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wave_box, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_align(wave_box, LV_ALIGN_TOP_MID, 0, 43);
    lv_obj_set_scrollable(wave_box, false);

    for (int i = 0; i < (int)MIDI_BAR_COUNT; i++) {
        lv_obj_t *bar = lv_obj_create(wave_box);
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar, 10, 4);
        lv_obj_set_style_radius(bar, 3, 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        s_bars[i] = bar;
    }

    lv_obj_t *prog_track = lv_obj_create(hero);
    lv_obj_remove_style_all(prog_track);
    lv_obj_set_size(prog_track, MIDI_PROG_W, 4);
    lv_obj_set_style_radius(prog_track, 2, 0);
    lv_obj_set_style_bg_color(prog_track, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(prog_track, LV_OPA_COVER, 0);
    lv_obj_align(prog_track, LV_ALIGN_BOTTOM_MID, 0, -16);
    lv_obj_set_scrollable(prog_track, false);

    s_prog_fill = lv_obj_create(prog_track);
    lv_obj_remove_style_all(s_prog_fill);
    lv_obj_set_size(s_prog_fill, 0, 4);
    lv_obj_set_style_radius(s_prog_fill, 2, 0);
    lv_obj_set_style_bg_opa(s_prog_fill, LV_OPA_COVER, 0);
    lv_obj_set_pos(s_prog_fill, 0, 0);

    s_elapsed_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_elapsed_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_elapsed_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_elapsed_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 2);

    s_total_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_total_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_total_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_total_lbl, LV_ALIGN_BOTTOM_RIGHT, 0, 2);

    /* Scrollable Playlist (206x116) */
    s_list = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, 206, 116);
    lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, 126);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 6, 0);
    lv_obj_set_style_pad_bottom(s_list, 4, 0);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(s_list, true);

    const int n = (int)g_midi_track_count;
    for (int i = 0; i < n && i < MIDI_MAX_ROWS; i++) {
        lv_obj_t *row = ui_create_card(s_list, 206, 34, 10, 0);

        lv_obj_t *icon = lv_label_create(row);
        lv_label_set_text(icon, "♪");
        lv_obj_set_style_text_font(icon, &font_sarasa_14, 0);
        lv_obj_align(icon, LV_ALIGN_LEFT_MID, 10, 0);

        lv_obj_t *title = lv_label_create(row);
        lv_obj_set_width(title, 126);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        lv_label_set_text(title, g_midi_tracks[i].title);
        lv_obj_set_style_text_font(title, &font_sarasa_14, 0);
        lv_obj_align(title, LV_ALIGN_LEFT_MID, 26, 0);

        char dbuf[12];
        fmt_mmss(g_midi_tracks[i].duration_ms, dbuf, sizeof(dbuf));
        lv_obj_t *dur = lv_label_create(row);
        lv_label_set_text(dur, dbuf);
        lv_obj_set_style_text_font(dur, &font_sarasa_14, 0);
        lv_obj_set_style_text_color(dur, ui_text_dim_color(), 0);
        lv_obj_align(dur, LV_ALIGN_RIGHT_MID, -10, 0);

        s_rows[i] = row;
        s_row_icons[i] = icon;
        s_row_titles[i] = title;
    }

    refresh_vol_pill();
    refresh_playlist(-1, MIDI_PLAY_IDLE, true);
    midi_ui_timer_cb(NULL);
    s_ui_timer = lv_timer_create(midi_ui_timer_cb, 80, NULL);

    if (ui_is_audio_ready()) {
        s_cancel = false;
        s_stopped = xSemaphoreCreateBinary();
        if (!s_stopped || xTaskCreate(midi_worker, "midi_play", 6144, NULL, 4, &s_task) != pdPASS) {
            if (s_stopped) {
                vSemaphoreDelete(s_stopped);
                s_stopped = NULL;
            }
            s_task = NULL;
            set_snap_state(MIDI_PLAY_ERR, -1, 0U, 0U, NULL, "TASK ERR");
        }
    }

    ui_shell_set_footer_hint(i18n_str(STR_HINT_MIDI));
}

static void midi_exit(void) {
    if (s_ui_timer) {
        lv_timer_delete(s_ui_timer);
        s_ui_timer = NULL;
    }
    if (s_task) {
        s_cancel = true;
        send_worker_cmd(MIDI_CMD_STOP, 0);
        if (s_stopped && xSemaphoreTake(s_stopped, pdMS_TO_TICKS(MIDI_STOP_MS)) == pdTRUE) {
            vTaskDelete(s_task);
            s_task = NULL;
            vSemaphoreDelete(s_stopped);
            s_stopped = NULL;
        } else {
            ESP_LOGE(TAG, "MIDI worker stop timed out");
        }
    } else if (s_stopped) {
        vSemaphoreDelete(s_stopped);
        s_stopped = NULL;
    }

    s_state_lbl = NULL;
    s_vol_pill = NULL;
    s_vol_lbl = NULL;
    s_idx_lbl = NULL;
    s_title_lbl = NULL;
    for (int i = 0; i < (int)MIDI_BAR_COUNT; i++) s_bars[i] = NULL;
    s_prog_fill = NULL;
    s_elapsed_lbl = NULL;
    s_total_lbl = NULL;
    s_list = NULL;
    for (int i = 0; i < MIDI_MAX_ROWS; i++) {
        s_rows[i] = NULL;
        s_row_icons[i] = NULL;
        s_row_titles[i] = NULL;
    }
}

static void midi_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    const int n = (int)g_midi_track_count;
    if (n <= 0) return;

    if (s_vol_edit) {
        if (ev != BSP_BTN_CLICK) return;
        uint8_t vol = app_settings_get()->volume_pct;
        if (btn == BSP_BTN_UP) {
            vol = vol + 10U > 100U ? 100U : (uint8_t)(vol + 10U);
            app_settings_set_volume(vol);
            refresh_vol_pill();
        } else if (btn == BSP_BTN_DOWN) {
            vol = vol <= 10U ? 10U : (uint8_t)(vol - 10U);
            app_settings_set_volume(vol);
            refresh_vol_pill();
        } else if (btn == BSP_BTN_OK) {
            s_vol_edit = false;
            app_settings_save();
            refresh_vol_pill();
            ui_shell_set_footer_hint(i18n_str(STR_HINT_MIDI));
        }
        return;
    }

    if (btn == BSP_BTN_OK && ev == BSP_BTN_DOUBLE) {
        s_vol_edit = true;
        refresh_vol_pill();
        ui_shell_set_footer_hint(i18n_str(STR_MIDI_VOL_EDIT));
        return;
    }

    if (ev == BSP_BTN_LONG && (btn == BSP_BTN_UP || btn == BSP_BTN_DOWN)) {
        if (btn == BSP_BTN_UP) {
            s_sel_idx = (s_sel_idx - 1 + n) % n;
        } else {
            s_sel_idx = (s_sel_idx + 1) % n;
        }
        if (ui_is_audio_ready() && s_task) {
            send_worker_cmd(MIDI_CMD_PLAY_TRACK, s_sel_idx);
        }
        taskENTER_CRITICAL(&s_mux);
        const int loaded = s_snap.loaded_track;
        const midi_play_state_t st = s_snap.state;
        taskEXIT_CRITICAL(&s_mux);
        refresh_playlist(loaded, st, true);
        return;
    }

    if (ev != BSP_BTN_CLICK) return;

    taskENTER_CRITICAL(&s_mux);
    const int loaded = s_snap.loaded_track;
    const midi_play_state_t st = s_snap.state;
    taskEXIT_CRITICAL(&s_mux);

    if (btn == BSP_BTN_UP) {
        s_sel_idx = (s_sel_idx - 1 + n) % n;
        refresh_playlist(loaded, st, true);
    } else if (btn == BSP_BTN_DOWN) {
        s_sel_idx = (s_sel_idx + 1) % n;
        refresh_playlist(loaded, st, true);
    } else if (btn == BSP_BTN_OK) {
        if (!ui_is_audio_ready() || !s_task) return;
        if (s_sel_idx != loaded || st == MIDI_PLAY_IDLE || st == MIDI_PLAY_ERR) {
            send_worker_cmd(MIDI_CMD_PLAY_TRACK, s_sel_idx);
        } else {
            send_worker_cmd(MIDI_CMD_TOGGLE_PAUSE, s_sel_idx);
        }
    }
}

static bool midi_on_back(void) {
    if (s_vol_edit) {
        s_vol_edit = false;
        app_settings_save();
        refresh_vol_pill();
        ui_shell_set_footer_hint(i18n_str(STR_HINT_MIDI));
        return true;
    }
    return false;
}

static void midi_preview(char *buf, size_t len) {
    if (ui_is_audio_ready()) {
        snprintf(buf, len, i18n_str(STR_MIDI_TRACKS), (int)g_midi_track_count);
    } else {
        snprintf(buf, len, "%s", i18n_str(STR_HOME_NA));
    }
}

const ui_app_desc_t g_app_midi = {
    .id = "midi",
    .title_id = STR_APP_MIDI,
    .subtitle_id = STR_SUB_MIDI,
    .icon = LV_SYMBOL_AUDIO,
    .badge_color = 0x06B6D4,
    .enter = midi_enter,
    .exit = midi_exit,
    .on_key = midi_on_key,
    .on_tick = NULL,
    .preview = midi_preview,
    .on_back = midi_on_back,
};
