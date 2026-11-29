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
#define MIDI_MAX_ROWS      24
#define INFO_TOP_PAUSE_TKS 38U  /* ~3.0 s pause when scroll is at top (80 ms tick) */
#define INFO_BOT_PAUSE_TKS 25U  /* ~2.0 s pause at bottom before returning to top */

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

typedef enum {
    MIDI_VIEW_NOW = 0,
    MIDI_VIEW_LIST,
    MIDI_VIEW_INFO,
    MIDI_VIEW_COUNT,
} midi_view_t;

typedef enum {
    INFO_SCROLL_PAUSE_TOP = 0,
    INFO_SCROLL_DOWN,
    INFO_SCROLL_PAUSE_BOT,
} info_scroll_phase_t;

typedef struct {
    midi_play_state_t state;
    int loaded_track;
    uint32_t pos_ms;
    uint32_t total_ms;
    uint8_t bands[MIDI_BAR_COUNT];
    char err_msg[24];
} midi_ui_snap_t;

typedef struct {
    const char *match_title;
    const char *year;
    uint32_t art_hex;
    str_id_t sub_id;
    str_id_t bg_id;
} midi_meta_entry_t;

static const midi_meta_entry_t MIDI_META_TABLE[] = {
    { "DATE A LIVE",                      "2013", 0xA855F7, STR_MIDI_SUB_DAL,     STR_MIDI_BG_DAL },
    { "GATE OF STEINER",                  "2009", 0x14B8A6, STR_MIDI_SUB_GOS,     STR_MIDI_BG_GOS },
    { "It's only the fairy tale",         "2004", 0xF472B6, STR_MIDI_SUB_FAIRY,   STR_MIDI_BG_FAIRY },
    { "LEVEL5 -judgelight-",              "2010", 0xF59E0B, STR_MIDI_SUB_L5J,     STR_MIDI_BG_L5J },
    { "STYX HELIX",                       "2016", 0x8B5CF6, STR_MIDI_SUB_STYX,    STR_MIDI_BG_STYX },
    { "Trust in you",                     "2014", 0xEC4899, STR_MIDI_SUB_TIY,     STR_MIDI_BG_TIY },
    { "only my railgun",                  "2009", 0x38BDF8, STR_MIDI_SUB_OMR,     STR_MIDI_BG_OMR },
    { "secret base ~君がくれたもの~",     "2011", 0xFB7185, STR_MIDI_SUB_SB,      STR_MIDI_BG_SB },
    { "sister's noise",                   "2013", 0x6366F1, STR_MIDI_SUB_SN,      STR_MIDI_BG_SN },
    { "ロストワンの号哭",                 "2013", 0xF97316, STR_MIDI_SUB_LOSTONE, STR_MIDI_BG_LOSTONE },
    { "恋は渾沌の隷也",                   "2013", 0x06B6D4, STR_MIDI_SUB_NYARUKO, STR_MIDI_BG_NYARUKO },
    { "最終鬼畜妹フランドール・S",        "2006", 0xEF4444, STR_MIDI_SUB_FLANDRE, STR_MIDI_BG_FLANDRE },
    { "東方萃夢想",                       "2004", 0x22C55E, STR_MIDI_SUB_THSMS,   STR_MIDI_BG_THSMS },
    { "深海少女",                         "2010", 0x0EA5E9, STR_MIDI_SUB_SHINKAI, STR_MIDI_BG_SHINKAI },
    { "終わりの世界から",                 "2012", 0xEAB308, STR_MIDI_SUB_OWARI,   STR_MIDI_BG_OWARI },
};

static const midi_meta_entry_t *lookup_meta(const char *title) {
    static const midi_meta_entry_t fallback = {
        NULL, "MIDI", 0x06B6D4, STR_MIDI_SUB_FALLBACK, STR_MIDI_BG_FALLBACK
    };
    if (!title) return &fallback;
    for (size_t i = 0; i < sizeof(MIDI_META_TABLE) / sizeof(MIDI_META_TABLE[0]); i++) {
        if (strcmp(title, MIDI_META_TABLE[i].match_title) == 0) {
            return &MIDI_META_TABLE[i];
        }
    }
    return &fallback;
}

static uint32_t tint_hex(uint32_t hex) {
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

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static midi_ui_snap_t s_snap;
static midi_cmd_type_t s_pending_cmd = MIDI_CMD_NONE;
static int s_pending_track = 0;

static TaskHandle_t s_task = NULL;
static SemaphoreHandle_t s_stopped = NULL;
static volatile bool s_cancel = false;

static int s_sel_idx = 0;
static midi_view_t s_view = MIDI_VIEW_NOW;
static uint8_t s_vol_flash_ticks = 0U;
static uint8_t s_bar_smooth[MIDI_BAR_COUNT];
static int s_last_loaded = -1;
static midi_play_state_t s_last_state = MIDI_PLAY_IDLE;
static int s_last_show_idx = -1;
static int32_t s_last_pos_sec = -1;
static int32_t s_last_total_sec = -1;
static int32_t s_last_prog_w = -1;
static int s_last_active_vis = -1;
static char s_last_state_str[24];
static info_scroll_phase_t s_info_scroll_phase = INFO_SCROLL_PAUSE_TOP;
static uint16_t s_info_scroll_ticks = 0U;

/* Top bar */
static lv_obj_t *s_tab_pills[MIDI_VIEW_COUNT];
static lv_obj_t *s_tab_lbls[MIDI_VIEW_COUNT];
static lv_obj_t *s_vol_pill = NULL;
static lv_obj_t *s_vol_lbl = NULL;

/* View containers */
static lv_obj_t *s_now_pane = NULL;
static lv_obj_t *s_list_pane = NULL;
static lv_obj_t *s_info_pane = NULL;

/* Now Playing widgets */
static lv_obj_t *s_art_box = NULL;
static lv_obj_t *s_art_ring = NULL;
static lv_obj_t *s_art_icon = NULL;
static lv_obj_t *s_art_year = NULL;
static lv_obj_t *s_title_lbl = NULL;
static lv_obj_t *s_sub_lbl = NULL;
static lv_obj_t *s_bars[MIDI_BAR_COUNT];
static lv_obj_t *s_state_lbl = NULL;
static lv_obj_t *s_idx_lbl = NULL;
static lv_obj_t *s_prog_fill = NULL;
static lv_obj_t *s_prog_knob = NULL;
static lv_obj_t *s_elapsed_lbl = NULL;
static lv_obj_t *s_total_lbl = NULL;
static lv_obj_t *s_trans_play_lbl = NULL;

/* Playlist widgets */
static lv_obj_t *s_list = NULL;
static lv_obj_t *s_rows[MIDI_MAX_ROWS];
static lv_obj_t *s_row_icons[MIDI_MAX_ROWS];
static lv_obj_t *s_row_titles[MIDI_MAX_ROWS];

/* Info view widgets */
static lv_obj_t *s_info_swatch = NULL;
static lv_obj_t *s_info_swatch_icon = NULL;
static lv_obj_t *s_info_title = NULL;
static lv_obj_t *s_info_sub = NULL;
static lv_obj_t *s_info_body = NULL;
static lv_obj_t *s_info_stats = NULL;
static lv_obj_t *s_info_bg = NULL;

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
        if (blocks_since_log >= 430U) {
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
    const bool flash = (s_vol_flash_ticks > 0U);
    lv_label_set_text_fmt(s_vol_lbl, "%u%%", (unsigned)vol);
    lv_obj_set_style_bg_color(s_vol_pill, flash ? ui_accent_tint_color() : ui_card_color(), 0);
    lv_obj_set_style_border_color(s_vol_pill, flash ? accent : ui_border_color(), 0);
    lv_obj_set_style_text_color(s_vol_lbl, flash ? accent : ui_text_sub_color(), 0);
}

static void refresh_tabs_and_panes(void) {
    const lv_color_t accent = ui_accent_color();
    const lv_color_t tint = ui_accent_tint_color();

    for (int i = 0; i < MIDI_VIEW_COUNT; i++) {
        if (!s_tab_pills[i] || !s_tab_lbls[i]) continue;
        const bool active = (i == (int)s_view);
        lv_obj_set_style_bg_color(s_tab_pills[i], active ? tint : ui_card_color(), 0);
        lv_obj_set_style_border_color(s_tab_pills[i], active ? accent : ui_border_color(), 0);
        lv_obj_set_style_text_color(s_tab_lbls[i], active ? accent : ui_text_sub_color(), 0);
    }

    if (s_now_pane) lv_obj_set_hidden(s_now_pane, s_view != MIDI_VIEW_NOW);
    if (s_list_pane) lv_obj_set_hidden(s_list_pane, s_view != MIDI_VIEW_LIST);
    if (s_info_pane) lv_obj_set_hidden(s_info_pane, s_view != MIDI_VIEW_INFO);

    if (s_view == MIDI_VIEW_LIST) {
        ui_shell_set_footer_hint(i18n_str(STR_HINT_MIDI_LIST));
    } else if (s_view == MIDI_VIEW_INFO) {
        ui_shell_set_footer_hint(i18n_str(STR_HINT_MIDI_INFO));
    } else {
        ui_shell_set_footer_hint(i18n_str(STR_HINT_MIDI));
    }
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
                is_loaded ? accent : (sel ? ui_text_color() : lv_color_hex(lookup_meta(g_midi_tracks[i].title)->art_hex)),
                0);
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

static void reset_info_scroll(void) {
    s_info_scroll_phase = INFO_SCROLL_PAUSE_TOP;
    s_info_scroll_ticks = 0U;
    if (s_info_body) {
        lv_obj_scroll_to_y(s_info_body, 0, LV_ANIM_OFF);
        lv_obj_update_layout(s_info_body);
    }
}

static void step_info_auto_scroll(void) {
    if (s_view != MIDI_VIEW_INFO || !s_info_body) return;

    const int32_t rem = lv_obj_get_scroll_bottom(s_info_body);
    const int32_t cur_y = lv_obj_get_scroll_y(s_info_body);
    if (rem <= 0 && cur_y <= 0) {
        s_info_scroll_phase = INFO_SCROLL_PAUSE_TOP;
        s_info_scroll_ticks = 0U;
        return;
    }

    if (s_info_scroll_phase == INFO_SCROLL_PAUSE_TOP) {
        s_info_scroll_ticks++;
        if (s_info_scroll_ticks >= INFO_TOP_PAUSE_TKS) {
            s_info_scroll_phase = INFO_SCROLL_DOWN;
            s_info_scroll_ticks = 0U;
        }
    } else if (s_info_scroll_phase == INFO_SCROLL_DOWN) {
        if (rem > 0) {
            lv_obj_scroll_to_y(s_info_body, cur_y + 1, LV_ANIM_OFF);
        } else {
            s_info_scroll_phase = INFO_SCROLL_PAUSE_BOT;
            s_info_scroll_ticks = 0U;
        }
    } else {
        s_info_scroll_ticks++;
        if (s_info_scroll_ticks >= INFO_BOT_PAUSE_TKS) {
            lv_obj_scroll_to_y(s_info_body, 0, LV_ANIM_ON);
            s_info_scroll_phase = INFO_SCROLL_PAUSE_TOP;
            s_info_scroll_ticks = 0U;
        }
    }
}

static void refresh_track_metadata(int show_idx) {
    const midi_track_info_t *info = &g_midi_tracks[show_idx];
    const midi_meta_entry_t *meta = lookup_meta(info->title);
    const lv_color_t art_col = lv_color_hex(meta->art_hex);
    const lv_color_t art_bg = lv_color_hex(tint_hex(meta->art_hex));
    const char *sub_txt = i18n_str(meta->sub_id);
    const char *bg_txt = i18n_str(meta->bg_id);

    if (s_idx_lbl) {
        lv_label_set_text_fmt(s_idx_lbl, "%d/%d", show_idx + 1, (int)g_midi_track_count);
    }
    if (s_art_box) {
        lv_obj_set_style_bg_color(s_art_box, art_bg, 0);
        lv_obj_set_style_border_color(s_art_box, art_col, 0);
    }
    if (s_art_ring) {
        lv_obj_set_style_border_color(s_art_ring, art_col, 0);
    }
    if (s_art_icon) {
        lv_obj_set_style_text_color(s_art_icon, art_col, 0);
    }
    if (s_art_year) {
        lv_label_set_text(s_art_year, meta->year);
        lv_obj_set_style_text_color(s_art_year, art_col, 0);
    }
    if (s_title_lbl) {
        lv_label_set_text(s_title_lbl, info->title);
    }
    if (s_sub_lbl) {
        lv_label_set_text(s_sub_lbl, sub_txt);
        lv_obj_set_style_text_color(s_sub_lbl, art_col, 0);
    }

    if (s_info_swatch) {
        lv_obj_set_style_bg_color(s_info_swatch, art_bg, 0);
        lv_obj_set_style_border_color(s_info_swatch, art_col, 0);
    }
    if (s_info_swatch_icon) {
        lv_obj_set_style_text_color(s_info_swatch_icon, art_col, 0);
    }
    if (s_info_title) {
        lv_label_set_text(s_info_title, info->title);
    }
    if (s_info_sub) {
        lv_label_set_text(s_info_sub, sub_txt);
        lv_obj_set_style_text_color(s_info_sub, art_col, 0);
    }
    if (s_info_stats) {
        lv_label_set_text_fmt(s_info_stats, i18n_str(STR_MIDI_NOTES_FMT), (unsigned)info->note_count);
    }
    if (s_info_bg) {
        lv_label_set_text(s_info_bg, bg_txt);
    }
    reset_info_scroll();
}

static void midi_ui_timer_cb(lv_timer_t *timer) {
    (void)timer;
    if (s_vol_flash_ticks > 0U) {
        s_vol_flash_ticks--;
        if (s_vol_flash_ticks == 0U) {
            refresh_vol_pill();
        }
    }

    midi_ui_snap_t snap;
    taskENTER_CRITICAL(&s_mux);
    snap = s_snap;
    taskEXIT_CRITICAL(&s_mux);

    const lv_color_t accent = ui_accent_color();
    const int show_idx = (s_view == MIDI_VIEW_NOW && snap.loaded_track >= 0 &&
                          snap.loaded_track < (int)g_midi_track_count)
                             ? snap.loaded_track
                             : s_sel_idx;
    const midi_track_info_t *info = &g_midi_tracks[show_idx];

    if (s_state_lbl) {
        const char *st_str = i18n_str(STR_MIDI_READY);
        lv_color_t st_col = ui_text_sub_color();
        const char *trans_sym = LV_SYMBOL_PLAY;
        if (!ui_is_audio_ready()) {
            st_str = i18n_str(STR_REC_AUDIO_NA);
            st_col = ui_red_color();
        } else if (snap.state == MIDI_PLAY_RUNNING) {
            st_str = i18n_str(STR_MIDI_PLAYING);
            st_col = accent;
            trans_sym = LV_SYMBOL_PAUSE;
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
            if (s_trans_play_lbl) {
                lv_label_set_text(s_trans_play_lbl, trans_sym);
                lv_obj_set_style_text_color(
                    s_trans_play_lbl,
                    (snap.state == MIDI_PLAY_RUNNING) ? accent : ui_text_color(), 0);
            }
        }
    }

    if (show_idx != s_last_show_idx) {
        s_last_show_idx = show_idx;
        refresh_track_metadata(show_idx);
    }

    const uint32_t total_ms = (snap.loaded_track == show_idx && snap.total_ms > 0U)
                                  ? snap.total_ms
                                  : info->duration_ms;
    const uint32_t pos_ms = (snap.loaded_track == show_idx) ? snap.pos_ms : 0U;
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
            if (s_prog_knob) {
                int32_t kx = w - 4;
                if (kx < 0) kx = 0;
                if (kx > MIDI_PROG_W - 8) kx = MIDI_PROG_W - 8;
                lv_obj_set_x(s_prog_knob, kx);
                lv_obj_set_style_bg_color(s_prog_knob, accent, 0);
            }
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
            const int32_t h = 3 + ((int32_t)s_bar_smooth[i] * 22) / 100;
            lv_obj_set_height(s_bars[i], h);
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

    if (timer != NULL) {
        step_info_auto_scroll();
    }
}

static void switch_view_mode(midi_view_t next_view) {
    s_view = (midi_view_t)(next_view % MIDI_VIEW_COUNT);
    s_last_show_idx = -1;
    refresh_tabs_and_panes();
    if (s_view == MIDI_VIEW_LIST) {
        taskENTER_CRITICAL(&s_mux);
        const int loaded = s_snap.loaded_track;
        const midi_play_state_t st = s_snap.state;
        taskEXIT_CRITICAL(&s_mux);
        refresh_playlist(loaded, st, true);
    } else if (s_view == MIDI_VIEW_INFO) {
        reset_info_scroll();
    }
    midi_ui_timer_cb(NULL);
}

static void midi_enter(lv_obj_t *viewport) {
    if (s_sel_idx < 0 || s_sel_idx >= (int)g_midi_track_count) {
        s_sel_idx = 0;
    }
    s_view = MIDI_VIEW_NOW; /* Default opens iPod-like Now Playing interface */
    s_vol_flash_ticks = 0U;
    s_pending_cmd = MIDI_CMD_NONE;
    s_last_loaded = -2;
    s_last_state = MIDI_PLAY_IDLE;
    s_last_show_idx = -1;
    s_last_pos_sec = -1;
    s_last_total_sec = -1;
    s_last_prog_w = -1;
    s_last_active_vis = -1;
    s_last_state_str[0] = '\0';
    memset(s_bar_smooth, 4, sizeof(s_bar_smooth));
    set_snap_state(ui_is_audio_ready() ? MIDI_PLAY_IDLE : MIDI_PLAY_ERR,
                   -1, 0U, g_midi_tracks[s_sel_idx].duration_ms, NULL,
                   ui_is_audio_ready() ? NULL : i18n_str(STR_REC_AUDIO_NA));

    /* Top Mode Tabs + Volume Pill */
    lv_obj_t *top_bar = lv_obj_create(viewport);
    lv_obj_remove_style_all(top_bar);
    lv_obj_set_size(top_bar, 208, 22);
    lv_obj_align(top_bar, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_scrollable(top_bar, false);

    lv_obj_t *tabs_row = lv_obj_create(top_bar);
    lv_obj_remove_style_all(tabs_row);
    lv_obj_set_size(tabs_row, LV_SIZE_CONTENT, 22);
    lv_obj_set_flex_flow(tabs_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(tabs_row, 4, 0);
    lv_obj_align(tabs_row, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_scrollable(tabs_row, false);

    static const str_id_t tab_ids[MIDI_VIEW_COUNT] = {
        STR_MIDI_NOW, STR_MIDI_LIST, STR_MIDI_INFO
    };
    for (int i = 0; i < MIDI_VIEW_COUNT; i++) {
        lv_obj_t *p = lv_obj_create(tabs_row);
        lv_obj_remove_style_all(p);
        lv_obj_set_size(p, LV_SIZE_CONTENT, 20);
        lv_obj_set_style_radius(p, 7, 0);
        lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(p, 1, 0);
        lv_obj_set_style_pad_hor(p, 7, 0);
        lv_obj_set_scrollable(p, false);

        lv_obj_t *l = lv_label_create(p);
        lv_label_set_text(l, i18n_str(tab_ids[i]));
        lv_obj_set_style_text_font(l, &font_sarasa_14, 0);
        lv_obj_center(l);
        s_tab_pills[i] = p;
        s_tab_lbls[i] = l;
    }

    s_vol_pill = lv_obj_create(top_bar);
    lv_obj_remove_style_all(s_vol_pill);
    lv_obj_set_size(s_vol_pill, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_radius(s_vol_pill, 7, 0);
    lv_obj_set_style_bg_opa(s_vol_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_vol_pill, 1, 0);
    lv_obj_set_style_pad_hor(s_vol_pill, 6, 0);
    lv_obj_align(s_vol_pill, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_scrollable(s_vol_pill, false);

    s_vol_lbl = lv_label_create(s_vol_pill);
    lv_obj_set_style_text_font(s_vol_lbl, &font_sarasa_14, 0);
    lv_obj_center(s_vol_lbl);

    /* === Pane 0: iPod-like Now Playing === */
    s_now_pane = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_now_pane);
    lv_obj_set_size(s_now_pane, UI_SCREEN_W, 224);
    lv_obj_set_pos(s_now_pane, 0, 30);
    lv_obj_set_scrollable(s_now_pane, false);

    lv_obj_t *hero = ui_create_card(s_now_pane, 208, 176, 14, 12);
    lv_obj_align(hero, LV_ALIGN_TOP_MID, 0, 2);

    /* Album art cover tile (68x68) */
    s_art_box = lv_obj_create(hero);
    lv_obj_remove_style_all(s_art_box);
    lv_obj_set_size(s_art_box, 68, 68);
    lv_obj_set_style_radius(s_art_box, 12, 0);
    lv_obj_set_style_bg_opa(s_art_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_art_box, 1, 0);
    lv_obj_set_pos(s_art_box, 0, 4);
    lv_obj_set_scrollable(s_art_box, false);

    s_art_ring = lv_obj_create(s_art_box);
    lv_obj_remove_style_all(s_art_ring);
    lv_obj_set_size(s_art_ring, 38, 38);
    lv_obj_set_style_radius(s_art_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(s_art_ring, 2, 0);
    lv_obj_set_style_bg_color(s_art_ring, ui_card_color(), 0);
    lv_obj_set_style_bg_opa(s_art_ring, LV_OPA_COVER, 0);
    lv_obj_align(s_art_ring, LV_ALIGN_CENTER, 0, -7);

    s_art_icon = lv_label_create(s_art_ring);
    lv_label_set_text(s_art_icon, LV_SYMBOL_AUDIO);
    lv_obj_set_style_text_font(s_art_icon, &lv_font_montserrat_14, 0);
    lv_obj_center(s_art_icon);

    s_art_year = lv_label_create(s_art_box);
    lv_obj_set_style_text_font(s_art_year, &lv_font_montserrat_10, 0);
    lv_obj_align(s_art_year, LV_ALIGN_BOTTOM_MID, 0, -3);

    /* Track title, artist/work & spectrum */
    s_title_lbl = lv_label_create(hero);
    lv_obj_set_width(s_title_lbl, 108);
    lv_label_set_long_mode(s_title_lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(s_title_lbl, &font_sarasa_18, 0);
    lv_obj_set_style_text_color(s_title_lbl, ui_text_color(), 0);
    lv_obj_set_pos(s_title_lbl, 76, 4);

    s_sub_lbl = lv_label_create(hero);
    lv_obj_set_width(s_sub_lbl, 108);
    lv_label_set_long_mode(s_sub_lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(s_sub_lbl, &font_sarasa_14, 0);
    lv_obj_set_pos(s_sub_lbl, 76, 28);

    lv_obj_t *wave_box = lv_obj_create(hero);
    lv_obj_remove_style_all(wave_box);
    lv_obj_set_size(wave_box, 108, 26);
    lv_obj_set_flex_flow(wave_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wave_box, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_pos(wave_box, 76, 52);
    lv_obj_set_scrollable(wave_box, false);

    for (int i = 0; i < (int)MIDI_BAR_COUNT; i++) {
        lv_obj_t *bar = lv_obj_create(wave_box);
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar, 6, 3);
        lv_obj_set_style_radius(bar, 2, 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        s_bars[i] = bar;
    }

    s_state_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_state_lbl, &font_sarasa_14, 0);
    lv_obj_set_pos(s_state_lbl, 0, 90);

    s_idx_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_idx_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_idx_lbl, ui_text_dim_color(), 0);
    lv_obj_align(s_idx_lbl, LV_ALIGN_TOP_RIGHT, 0, 90);

    /* iPod Scrubber Bar + Knob */
    lv_obj_t *prog_wrap = lv_obj_create(hero);
    lv_obj_remove_style_all(prog_wrap);
    lv_obj_set_size(prog_wrap, MIDI_PROG_W, 8);
    lv_obj_align(prog_wrap, LV_ALIGN_BOTTOM_MID, 0, -22);
    lv_obj_set_scrollable(prog_wrap, false);

    lv_obj_t *prog_track = lv_obj_create(prog_wrap);
    lv_obj_remove_style_all(prog_track);
    lv_obj_set_size(prog_track, MIDI_PROG_W, 4);
    lv_obj_set_style_radius(prog_track, 2, 0);
    lv_obj_set_style_bg_color(prog_track, ui_track_color(), 0);
    lv_obj_set_style_bg_opa(prog_track, LV_OPA_COVER, 0);
    lv_obj_align(prog_track, LV_ALIGN_CENTER, 0, 0);

    s_prog_fill = lv_obj_create(prog_track);
    lv_obj_remove_style_all(s_prog_fill);
    lv_obj_set_size(s_prog_fill, 0, 4);
    lv_obj_set_style_radius(s_prog_fill, 2, 0);
    lv_obj_set_style_bg_opa(s_prog_fill, LV_OPA_COVER, 0);

    s_prog_knob = lv_obj_create(prog_wrap);
    lv_obj_remove_style_all(s_prog_knob);
    lv_obj_set_size(s_prog_knob, 8, 8);
    lv_obj_set_style_radius(s_prog_knob, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_prog_knob, LV_OPA_COVER, 0);
    lv_obj_set_pos(s_prog_knob, 0, 0);

    s_elapsed_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_elapsed_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_elapsed_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_elapsed_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    s_total_lbl = lv_label_create(hero);
    lv_obj_set_style_text_font(s_total_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_total_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_total_lbl, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

    /* iPod Transport Strip */
    lv_obj_t *trans_card = ui_create_card(s_now_pane, 208, 34, 12, 0);
    lv_obj_align(trans_card, LV_ALIGN_TOP_MID, 0, 184);

    lv_obj_t *prev_lbl = lv_label_create(trans_card);
    lv_label_set_text(prev_lbl, LV_SYMBOL_PREV);
    lv_obj_set_style_text_font(prev_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(prev_lbl, ui_text_sub_color(), 0);
    lv_obj_align(prev_lbl, LV_ALIGN_LEFT_MID, 26, 0);

    s_trans_play_lbl = lv_label_create(trans_card);
    lv_label_set_text(s_trans_play_lbl, LV_SYMBOL_PLAY);
    lv_obj_set_style_text_font(s_trans_play_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_trans_play_lbl, ui_text_color(), 0);
    lv_obj_center(s_trans_play_lbl);

    lv_obj_t *next_lbl = lv_label_create(trans_card);
    lv_label_set_text(next_lbl, LV_SYMBOL_NEXT);
    lv_obj_set_style_text_font(next_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(next_lbl, ui_text_sub_color(), 0);
    lv_obj_align(next_lbl, LV_ALIGN_RIGHT_MID, -26, 0);

    /* === Pane 1: Playlist === */
    s_list_pane = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_list_pane);
    lv_obj_set_size(s_list_pane, UI_SCREEN_W, 224);
    lv_obj_set_pos(s_list_pane, 0, 30);
    lv_obj_set_scrollable(s_list_pane, false);

    s_list = lv_obj_create(s_list_pane);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, 208, 222);
    lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 6, 0);
    lv_obj_set_style_pad_bottom(s_list, 6, 0);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scrollable(s_list, true);

    const int n = (int)g_midi_track_count;
    for (int i = 0; i < n && i < MIDI_MAX_ROWS; i++) {
        lv_obj_t *row = ui_create_card(s_list, 208, 36, 10, 0);

        lv_obj_t *icon = lv_label_create(row);
        lv_label_set_text(icon, "♪");
        lv_obj_set_style_text_font(icon, &font_sarasa_14, 0);
        lv_obj_align(icon, LV_ALIGN_LEFT_MID, 10, 0);

        lv_obj_t *title = lv_label_create(row);
        lv_obj_set_width(title, 128);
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

    /* === Pane 2: Track Info & Background === */
    s_info_pane = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_info_pane);
    lv_obj_set_size(s_info_pane, UI_SCREEN_W, 224);
    lv_obj_set_pos(s_info_pane, 0, 30);
    lv_obj_set_scrollable(s_info_pane, false);

    lv_obj_t *info_hdr = ui_create_card(s_info_pane, 208, 56, 12, 8);
    lv_obj_align(info_hdr, LV_ALIGN_TOP_MID, 0, 0);

    s_info_swatch = lv_obj_create(info_hdr);
    lv_obj_remove_style_all(s_info_swatch);
    lv_obj_set_size(s_info_swatch, 36, 36);
    lv_obj_set_style_radius(s_info_swatch, 8, 0);
    lv_obj_set_style_bg_opa(s_info_swatch, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_info_swatch, 1, 0);
    lv_obj_align(s_info_swatch, LV_ALIGN_LEFT_MID, 0, 0);

    s_info_swatch_icon = lv_label_create(s_info_swatch);
    lv_label_set_text(s_info_swatch_icon, LV_SYMBOL_AUDIO);
    lv_obj_set_style_text_font(s_info_swatch_icon, &lv_font_montserrat_14, 0);
    lv_obj_center(s_info_swatch_icon);

    s_info_title = lv_label_create(info_hdr);
    lv_obj_set_width(s_info_title, 144);
    lv_label_set_long_mode(s_info_title, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(s_info_title, &font_sarasa_18, 0);
    lv_obj_set_style_text_color(s_info_title, ui_text_color(), 0);
    lv_obj_set_pos(s_info_title, 44, -2);

    s_info_sub = lv_label_create(info_hdr);
    lv_obj_set_width(s_info_sub, 144);
    lv_label_set_long_mode(s_info_sub, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(s_info_sub, &font_sarasa_14, 0);
    lv_obj_set_pos(s_info_sub, 44, 20);

    s_info_body = ui_create_card(s_info_pane, 208, 160, 12, 10);
    lv_obj_align(s_info_body, LV_ALIGN_TOP_MID, 0, 62);
    lv_obj_set_layout(s_info_body, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(s_info_body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_info_body, 5, 0);
    lv_obj_set_scrollbar_mode(s_info_body, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scrollable(s_info_body, true);

    s_info_stats = lv_label_create(s_info_body);
    lv_obj_set_width(s_info_stats, 184);
    lv_obj_set_style_text_font(s_info_stats, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_info_stats, ui_accent_color(), 0);

    s_info_bg = lv_label_create(s_info_body);
    lv_obj_set_width(s_info_bg, 184);
    lv_label_set_long_mode(s_info_bg, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_info_bg, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_info_bg, ui_text_body_color(), 0);

    refresh_vol_pill();
    refresh_tabs_and_panes();
    refresh_playlist(-1, MIDI_PLAY_IDLE, false);
    midi_ui_timer_cb(NULL);
    s_ui_timer = lv_timer_create(midi_ui_timer_cb, 80, NULL);

    if (ui_is_audio_ready()) {
        s_cancel = false;
        s_stopped = xSemaphoreCreateBinary();
        if (!s_stopped || xTaskCreate(midi_worker, "midi_play", 4608, NULL, 4, &s_task) != pdPASS) {
            if (s_stopped) {
                vSemaphoreDelete(s_stopped);
                s_stopped = NULL;
            }
            s_task = NULL;
            set_snap_state(MIDI_PLAY_ERR, -1, 0U, 0U, NULL, "TASK ERR");
        }
    }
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

    for (int i = 0; i < MIDI_VIEW_COUNT; i++) {
        s_tab_pills[i] = NULL;
        s_tab_lbls[i] = NULL;
    }
    s_vol_pill = NULL;
    s_vol_lbl = NULL;
    s_now_pane = NULL;
    s_list_pane = NULL;
    s_info_pane = NULL;
    s_art_box = NULL;
    s_art_ring = NULL;
    s_art_icon = NULL;
    s_art_year = NULL;
    s_title_lbl = NULL;
    s_sub_lbl = NULL;
    for (int i = 0; i < (int)MIDI_BAR_COUNT; i++) s_bars[i] = NULL;
    s_state_lbl = NULL;
    s_idx_lbl = NULL;
    s_prog_fill = NULL;
    s_prog_knob = NULL;
    s_elapsed_lbl = NULL;
    s_total_lbl = NULL;
    s_trans_play_lbl = NULL;
    s_list = NULL;
    for (int i = 0; i < MIDI_MAX_ROWS; i++) {
        s_rows[i] = NULL;
        s_row_icons[i] = NULL;
        s_row_titles[i] = NULL;
    }
    s_info_swatch = NULL;
    s_info_swatch_icon = NULL;
    s_info_title = NULL;
    s_info_sub = NULL;
    s_info_body = NULL;
    s_info_stats = NULL;
    s_info_bg = NULL;
}

static void midi_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    const int n = (int)g_midi_track_count;
    if (n <= 0) return;

    if (btn == BSP_BTN_OK && ev == BSP_BTN_DOUBLE) {
        switch_view_mode((midi_view_t)(s_view + 1));
        return;
    }

    if (ev == BSP_BTN_LONG && (btn == BSP_BTN_UP || btn == BSP_BTN_DOWN)) {
        uint8_t vol = app_settings_get()->volume_pct;
        if (btn == BSP_BTN_UP) {
            vol = vol + 10U > 100U ? 100U : (uint8_t)(vol + 10U);
        } else {
            vol = vol <= 10U ? 10U : (uint8_t)(vol - 10U);
        }
        app_settings_set_volume(vol);
        app_settings_save();
        s_vol_flash_ticks = 18U;
        refresh_vol_pill();
        return;
    }

    if (ev != BSP_BTN_CLICK) return;

    taskENTER_CRITICAL(&s_mux);
    const int loaded = s_snap.loaded_track;
    const midi_play_state_t st = s_snap.state;
    taskEXIT_CRITICAL(&s_mux);

    if (s_view == MIDI_VIEW_NOW) {
        if (btn == BSP_BTN_UP || btn == BSP_BTN_DOWN) {
            const int base = (loaded >= 0 && loaded < n) ? loaded : s_sel_idx;
            s_sel_idx = (btn == BSP_BTN_UP) ? ((base - 1 + n) % n) : ((base + 1) % n);
            if (ui_is_audio_ready() && s_task && (st == MIDI_PLAY_RUNNING || st == MIDI_PLAY_PAUSED)) {
                send_worker_cmd(MIDI_CMD_PLAY_TRACK, s_sel_idx);
            } else {
                s_last_show_idx = -1;
                midi_ui_timer_cb(NULL);
            }
            refresh_playlist(loaded, st, false);
        } else if (btn == BSP_BTN_OK) {
            if (!ui_is_audio_ready() || !s_task) return;
            if (loaded < 0 || st == MIDI_PLAY_IDLE || st == MIDI_PLAY_ERR) {
                send_worker_cmd(MIDI_CMD_PLAY_TRACK, s_sel_idx);
            } else {
                send_worker_cmd(MIDI_CMD_TOGGLE_PAUSE, loaded);
            }
        }
        return;
    }

    if (s_view == MIDI_VIEW_LIST) {
        if (btn == BSP_BTN_UP) {
            s_sel_idx = (s_sel_idx - 1 + n) % n;
            refresh_playlist(loaded, st, true);
        } else if (btn == BSP_BTN_DOWN) {
            s_sel_idx = (s_sel_idx + 1) % n;
            refresh_playlist(loaded, st, true);
        } else if (btn == BSP_BTN_OK) {
            if (ui_is_audio_ready() && s_task) {
                if (s_sel_idx != loaded || st == MIDI_PLAY_IDLE || st == MIDI_PLAY_ERR) {
                    send_worker_cmd(MIDI_CMD_PLAY_TRACK, s_sel_idx);
                } else if (st == MIDI_PLAY_PAUSED) {
                    send_worker_cmd(MIDI_CMD_TOGGLE_PAUSE, s_sel_idx);
                }
            }
            switch_view_mode(MIDI_VIEW_NOW);
        }
        return;
    }

    /* MIDI_VIEW_INFO */
    if (btn == BSP_BTN_UP) {
        s_sel_idx = (s_sel_idx - 1 + n) % n;
        s_last_show_idx = -1;
        midi_ui_timer_cb(NULL);
    } else if (btn == BSP_BTN_DOWN) {
        s_sel_idx = (s_sel_idx + 1) % n;
        s_last_show_idx = -1;
        midi_ui_timer_cb(NULL);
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
    if (s_view != MIDI_VIEW_NOW) {
        switch_view_mode(MIDI_VIEW_NOW);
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
