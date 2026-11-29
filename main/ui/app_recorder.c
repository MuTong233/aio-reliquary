#include "ui_app.h"
#include "ui_theme.h"
#include "adpcm.h"
#include "app_settings.h"
#include "bsp_audio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "i18n.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static const char *TAG = "app_recorder";

#define AUDIO_SAMPLE_HZ       16000U
#define AUDIO_CHUNK_SAMPLES   512U
#define AUDIO_REC_SAMPLES     (AUDIO_SAMPLE_HZ * 4U) /* 4.0s @ 16kHz = 64000 samples = 32 KB ADPCM */
#define REC_BLOCK_BYTES       4096U
#define REC_BLOCK_SAMPLES     (REC_BLOCK_BYTES * 2U) /* 8192 samples per 4 KB block */
#define REC_MAX_BLOCKS        8U
#define REC_MIN_FREE_HEAP     16384U
#define AUDIO_STOP_MS         1500U
#define VU_BAR_COUNT          12

typedef enum {
    REC_CMD_CHIME = 1,
    REC_CMD_RECORD,
    REC_CMD_PLAY,
    REC_CMD_STOP,
} rec_cmd_t;

typedef enum {
    ACT_REC = 0,
    ACT_PLAY,
    ACT_CHIME,
    ACT_VOL,
    ACT_COUNT,
} rec_action_t;

typedef struct {
    char status[24];
    char detail[32];
    uint8_t peak_pct;
    uint32_t bar_color;
    bool busy;
    bool recording;
} rec_ui_state_t;

typedef struct {
    uint8_t *data;
    adpcm_state_t init_st;
    uint16_t samples;
} rec_block_t;

static const int16_t SINE_LUT[64] = {
        0,   588,  1170,  1741,  2296,  2828,  3333,  3806,
     4242,  4638,  4988,  5291,  5543,  5741,  5884,  5971,
     6000,  5971,  5884,  5741,  5543,  5291,  4988,  4638,
     4242,  3806,  3333,  2828,  2296,  1741,  1170,   588,
        0,  -588, -1170, -1741, -2296, -2828, -3333, -3806,
    -4242, -4638, -4988, -5291, -5543, -5741, -5884, -5971,
    -6000, -5971, -5884, -5741, -5543, -5291, -4988, -4638,
    -4242, -3806, -3333, -2828, -2296, -1741, -1170,  -588,
};

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static rec_ui_state_t s_ui = {
    .status = "",
    .detail = "",
    .peak_pct = 0,
    .bar_color = 0x5EEAD4,
    .busy = false,
    .recording = false,
};

static TaskHandle_t s_task;
static SemaphoreHandle_t s_stopped;
static volatile bool s_cancel;
static volatile bool s_stop_rec;

static rec_block_t s_blocks[REC_MAX_BLOCKS];
static size_t s_block_count = 0;
static size_t s_clip_samples = 0;

static rec_action_t s_sel_act = ACT_REC;
static bool s_vol_edit = false;
static uint8_t s_hist[VU_BAR_COUNT];

static lv_obj_t *s_status_lbl;
static lv_obj_t *s_detail_lbl;
static lv_obj_t *s_bars[VU_BAR_COUNT];
static lv_obj_t *s_pills[ACT_COUNT];
static lv_obj_t *s_pill_lbls[ACT_COUNT];
static lv_timer_t *s_ui_timer;

static void free_clip_blocks(void) {
    for (size_t i = 0; i < REC_MAX_BLOCKS; i++) {
        free(s_blocks[i].data);
        s_blocks[i].data = NULL;
        s_blocks[i].samples = 0U;
    }
    s_block_count = 0U;
    s_clip_samples = 0U;
}

static void set_ui_state(const char *status, const char *detail,
                         uint8_t pct, uint32_t color, bool busy, bool recording) {
    taskENTER_CRITICAL(&s_mux);
    if (status) snprintf(s_ui.status, sizeof(s_ui.status), "%s", status);
    if (detail) snprintf(s_ui.detail, sizeof(s_ui.detail), "%s", detail);
    s_ui.peak_pct = pct > 100U ? 100U : pct;
    s_ui.bar_color = color;
    s_ui.busy = busy;
    s_ui.recording = recording;
    taskEXIT_CRITICAL(&s_mux);
}

static void play_chime_worker(void) {
    if (!ui_is_audio_ready()) {
        set_ui_state(i18n_str(STR_REC_AUDIO_NA), i18n_str(STR_REC_NO_DEVICE), 0, 0xDC2626, false, false);
        return;
    }

    set_ui_state(i18n_str(STR_REC_CHIME), "C5 -> E5 -> G5", 20, app_settings_accent_hex(), true, false);
    if (bsp_audio_set_format(AUDIO_SAMPLE_HZ, 16, 1) != ESP_OK) {
        set_ui_state("FORMAT ERR", "16kHz / 16b", 0, 0xDC2626, false, false);
        return;
    }
    bsp_audio_set_volume(app_settings_get()->volume_pct);

    int16_t *buf = malloc(AUDIO_CHUNK_SAMPLES * sizeof(int16_t));
    if (!buf) {
        set_ui_state("NO MEMORY", "1 KB", 0, 0xDC2626, false, false);
        return;
    }

    static const uint16_t notes[3] = {523U, 659U, 784U};
    const uint32_t note_samples = (AUDIO_SAMPLE_HZ * 140U) / 1000U;
    const uint32_t fade_samples = 160U;

    for (size_t ni = 0; ni < 3 && !s_cancel; ni++) {
        const uint32_t phase_step = (uint32_t)(((uint64_t)notes[ni] << 22) / AUDIO_SAMPLE_HZ);
        uint32_t phase = 0;
        uint32_t pos = 0;

        set_ui_state(i18n_str(STR_REC_CHIME), "C5 -> E5 -> G5",
                     (uint8_t)(35U + ni * 30U), app_settings_accent_hex(), true, false);

        while (pos < note_samples && !s_cancel) {
            uint32_t n = note_samples - pos;
            if (n > AUDIO_CHUNK_SAMPLES) n = AUDIO_CHUNK_SAMPLES;
            for (uint32_t i = 0; i < n; i++) {
                const uint32_t sample_idx = pos + i;
                int32_t s = SINE_LUT[(phase >> 16) & 63U];
                phase += phase_step;
                if (sample_idx < fade_samples) {
                    s = (s * (int32_t)sample_idx) / (int32_t)fade_samples;
                } else if (note_samples - sample_idx < fade_samples) {
                    s = (s * (int32_t)(note_samples - sample_idx)) / (int32_t)fade_samples;
                }
                buf[i] = (int16_t)s;
            }
            if (bsp_audio_write(buf, n * sizeof(int16_t)) != ESP_OK) {
                free(buf);
                set_ui_state("WRITE FAIL", "I2S TX", 0, 0xDC2626, false, false);
                return;
            }
            pos += n;
        }
    }

    free(buf);
    if (!s_cancel) {
        char detail[32];
        if (s_clip_samples > 0) {
            const uint32_t tenths = (uint32_t)((s_clip_samples * 10U) / AUDIO_SAMPLE_HZ);
            snprintf(detail, sizeof(detail), "%lu.%lus",
                     (unsigned long)(tenths / 10U), (unsigned long)(tenths % 10U));
        } else {
            snprintf(detail, sizeof(detail), "C5 -> E5 -> G5");
        }
        set_ui_state(i18n_str(STR_REC_READY), detail, 0, 0x16A34A, false, false);
    }
}

static void record_worker(void) {
    if (!ui_is_audio_ready()) {
        set_ui_state(i18n_str(STR_REC_AUDIO_NA), i18n_str(STR_REC_NO_DEVICE), 0, 0xDC2626, false, false);
        return;
    }

    free_clip_blocks();
    s_stop_rec = false;
    set_ui_state(i18n_str(STR_REC_RECORDING), "0.0s / 4.0s", 0, 0xDC2626, true, true);
    if (bsp_audio_set_format(AUDIO_SAMPLE_HZ, 16, 1) != ESP_OK) {
        set_ui_state("FORMAT ERR", "16kHz / 16b", 0, 0xDC2626, false, false);
        return;
    }

    int16_t *chunk = malloc(AUDIO_CHUNK_SAMPLES * sizeof(int16_t));
    if (!chunk) {
        ESP_LOGE(TAG, "Failed to allocate 1KB chunk buffer");
        set_ui_state("NO MEMORY", "1 KB", 0, 0xDC2626, false, false);
        return;
    }

    adpcm_state_t enc_st;
    adpcm_state_init(&enc_st);

    size_t got = 0U;
    size_t blk_idx = 0U;
    while (got < AUDIO_REC_SAMPLES && blk_idx < REC_MAX_BLOCKS && !s_cancel && !s_stop_rec) {
        if (s_blocks[blk_idx].data == NULL) {
            if (blk_idx > 0U && esp_get_free_heap_size() < (REC_MIN_FREE_HEAP + REC_BLOCK_BYTES)) {
                ESP_LOGW(TAG, "Stopping recording early at %zu B ADPCM to preserve heap",
                         blk_idx * REC_BLOCK_BYTES);
                break;
            }
            s_blocks[blk_idx].data = malloc(REC_BLOCK_BYTES);
            if (!s_blocks[blk_idx].data) {
                if (blk_idx == 0U) {
                    free(chunk);
                    ESP_LOGE(TAG, "Failed to allocate initial 4KB ADPCM block");
                    set_ui_state("NO MEMORY", "4 KB", 0, 0xDC2626, false, false);
                    return;
                }
                ESP_LOGW(TAG, "ADPCM block %zu alloc failed, keeping partial clip", blk_idx);
                break;
            }
            s_blocks[blk_idx].init_st = enc_st;
            s_blocks[blk_idx].samples = 0U;
        }

        size_t n = AUDIO_REC_SAMPLES - got;
        const size_t blk_rem = REC_BLOCK_SAMPLES - s_blocks[blk_idx].samples;
        if (n > blk_rem) n = blk_rem;
        if (n > AUDIO_CHUNK_SAMPLES) n = AUDIO_CHUNK_SAMPLES;

        if (bsp_audio_read(chunk, n * sizeof(int16_t)) != ESP_OK) {
            free(chunk);
            if (!s_cancel) {
                set_ui_state("REC FAIL", "I2S RX", 0, 0xDC2626, false, false);
            }
            return;
        }

        int32_t peak = 0;
        for (size_t i = 0; i < n; i++) {
            int32_t v = chunk[i];
            if (v < 0) v = -v;
            if (v > peak) peak = v;
        }

        const size_t byte_off = s_blocks[blk_idx].samples / 2U;
        (void)adpcm_encode_block(chunk, n, s_blocks[blk_idx].data + byte_off, &enc_st);
        s_blocks[blk_idx].samples = (uint16_t)(s_blocks[blk_idx].samples + n);
        s_block_count = blk_idx + 1U;
        got += n;

        if (s_blocks[blk_idx].samples >= REC_BLOCK_SAMPLES) {
            blk_idx++;
        }

        uint32_t pct = (uint32_t)((peak * 100) / 32767);
        if (pct > 100U) pct = 100U;

        uint32_t color = 0x22C55E;
        if (pct >= 80U) color = 0xEF4444;
        else if (pct >= 50U) color = 0xF59E0B;

        const uint32_t tenths = (uint32_t)((got * 10U) / AUDIO_SAMPLE_HZ);
        char detail[32];
        snprintf(detail, sizeof(detail), "%lu.%lus / 4.0s",
                 (unsigned long)(tenths / 10U), (unsigned long)(tenths % 10U));
        set_ui_state(i18n_str(STR_REC_RECORDING), detail, (uint8_t)pct, color, true, true);
    }

    free(chunk);
    if (s_cancel) return;

    s_clip_samples = got;
    const uint32_t tenths = (uint32_t)((got * 10U) / AUDIO_SAMPLE_HZ);
    char detail[32];
    snprintf(detail, sizeof(detail), "%lu.%lus · %uKB",
             (unsigned long)(tenths / 10U), (unsigned long)(tenths % 10U),
             (unsigned)((got / 2U + 1023U) / 1024U));
    set_ui_state(i18n_str(STR_REC_SAVED), detail, 0, 0x22C55E, false, false);
}

static void play_clip_worker(void) {
    if (!ui_is_audio_ready()) {
        set_ui_state(i18n_str(STR_REC_AUDIO_NA), i18n_str(STR_REC_NO_DEVICE), 0, 0xDC2626, false, false);
        return;
    }
    if (s_block_count == 0U || s_clip_samples == 0U) {
        set_ui_state(i18n_str(STR_REC_EMPTY), i18n_str(STR_REC_RECORD_FIRST), 0, 0xD97706, false, false);
        return;
    }

    set_ui_state(i18n_str(STR_REC_PLAYING), "0%", 0, app_settings_accent_hex(), true, false);
    if (bsp_audio_set_format(AUDIO_SAMPLE_HZ, 16, 1) != ESP_OK) {
        set_ui_state("FORMAT ERR", "16kHz / 16b", 0, 0xDC2626, false, false);
        return;
    }
    bsp_audio_set_volume(app_settings_get()->volume_pct);

    int16_t *chunk = malloc(AUDIO_CHUNK_SAMPLES * sizeof(int16_t));
    if (!chunk) {
        set_ui_state("NO MEMORY", "1 KB", 0, 0xDC2626, false, false);
        return;
    }

    size_t played = 0U;
    for (size_t b = 0; b < s_block_count && !s_cancel; b++) {
        const rec_block_t *blk = &s_blocks[b];
        if (!blk->data || blk->samples == 0U) continue;
        adpcm_state_t dec_st = blk->init_st;
        size_t pos = 0U;

        while (pos < blk->samples && !s_cancel) {
            size_t n = blk->samples - pos;
            if (n > AUDIO_CHUNK_SAMPLES) n = AUDIO_CHUNK_SAMPLES;
            adpcm_decode_block(blk->data + (pos / 2U), n, chunk, &dec_st);

            if (bsp_audio_write(chunk, n * sizeof(int16_t)) != ESP_OK) {
                free(chunk);
                set_ui_state("PLAY FAIL", "I2S TX", 0, 0xDC2626, false, false);
                return;
            }

            int32_t peak = 0;
            for (size_t i = 0; i < n; i++) {
                int32_t v = chunk[i];
                if (v < 0) v = -v;
                if (v > peak) peak = v;
            }
            uint32_t vu = (uint32_t)((peak * 100) / 32767);
            if (vu > 100U) vu = 100U;

            pos += n;
            played += n;
            const uint8_t prog = (uint8_t)((played * 100U) / s_clip_samples);
            char detail[32];
            snprintf(detail, sizeof(detail), "%u%%", (unsigned)prog);
            set_ui_state(i18n_str(STR_REC_PLAYING), detail, (uint8_t)vu, app_settings_accent_hex(), true, false);
        }
    }

    free(chunk);
    if (!s_cancel) {
        const uint32_t tenths = (uint32_t)((s_clip_samples * 10U) / AUDIO_SAMPLE_HZ);
        char detail[32];
        snprintf(detail, sizeof(detail), "%lu.%lus",
                 (unsigned long)(tenths / 10U), (unsigned long)(tenths % 10U));
        set_ui_state(i18n_str(STR_REC_READY), detail, 0, 0x22C55E, false, false);
    }
}

static void audio_worker(void *arg) {
    (void)arg;
    for (;;) {
        uint32_t cmd = 0;
        if (xTaskNotifyWait(0, UINT32_MAX, &cmd, portMAX_DELAY) != pdTRUE) continue;
        if (cmd == REC_CMD_STOP) break;
        if (cmd == REC_CMD_CHIME) play_chime_worker();
        else if (cmd == REC_CMD_RECORD) record_worker();
        else if (cmd == REC_CMD_PLAY) play_clip_worker();
    }
    xSemaphoreGive(s_stopped);
    for (;;) vTaskSuspend(NULL);
}

static void refresh_pills(void) {
    const lv_color_t accent = ui_accent_color();
    if (s_pill_lbls[ACT_VOL]) {
        lv_label_set_text_fmt(s_pill_lbls[ACT_VOL],
                              s_vol_edit ? "%s %u%%*" : "%s %u%%",
                              i18n_str(STR_HOME_VOL),
                              (unsigned)app_settings_get()->volume_pct);
    }
    for (int i = 0; i < ACT_COUNT; i++) {
        if (!s_pills[i]) continue;
        const bool sel = (i == (int)s_sel_act);
        lv_obj_set_style_bg_color(s_pills[i], sel ? ui_card_sel_color() : ui_card_color(), 0);
        lv_obj_set_style_border_color(s_pills[i], sel ? accent : ui_border_color(), 0);
        if (s_pill_lbls[i]) {
            lv_obj_set_style_text_color(
                s_pill_lbls[i],
                sel ? accent : ui_text_body_color(), 0);
        }
    }
}

static void recorder_ui_timer_cb(lv_timer_t *timer) {
    (void)timer;
    rec_ui_state_t snap;
    taskENTER_CRITICAL(&s_mux);
    snap = s_ui;
    taskEXIT_CRITICAL(&s_mux);

    ui_shell_set_rec_indicator(snap.recording);

    if (s_status_lbl) {
        lv_label_set_text(s_status_lbl, snap.status);
        lv_obj_set_style_text_color(
            s_status_lbl,
            snap.recording ? ui_red_color() : ui_text_color(), 0);
    }
    if (s_detail_lbl) {
        lv_label_set_text(s_detail_lbl, snap.detail);
    }

    if (snap.busy) {
        for (int i = 0; i < VU_BAR_COUNT - 1; i++) {
            s_hist[i] = s_hist[i + 1];
        }
        s_hist[VU_BAR_COUNT - 1] = snap.peak_pct < 8U ? 8U : snap.peak_pct;
    } else {
        for (int i = 0; i < VU_BAR_COUNT; i++) {
            s_hist[i] = (s_hist[i] > 8U) ? (uint8_t)(s_hist[i] - 8U) : 6U;
        }
    }

    for (int i = 0; i < VU_BAR_COUNT; i++) {
        if (!s_bars[i]) continue;
        const int32_t h = 4 + ((int32_t)s_hist[i] * 38) / 100;
        lv_obj_set_height(s_bars[i], h);
        lv_obj_set_style_bg_color(
            s_bars[i],
            snap.busy ? lv_color_hex(snap.bar_color) : ui_track_color(), 0);
    }
}

static void recorder_enter(lv_obj_t *viewport) {
    s_sel_act = ACT_REC;
    s_vol_edit = false;
    for (int i = 0; i < VU_BAR_COUNT; i++) s_hist[i] = 6U;

    if (ui_is_audio_ready()) {
        set_ui_state(i18n_str(STR_REC_READY), i18n_str(STR_REC_SELECT_ACTION),
                     0, app_settings_accent_hex(), false, false);
    } else {
        set_ui_state(i18n_str(STR_REC_AUDIO_NA), i18n_str(STR_REC_NO_DEVICE),
                     0, 0xDC2626, false, false);
    }

    lv_obj_t *vu_card = ui_create_card(viewport, 206, 118, 14, 12);
    lv_obj_align(vu_card, LV_ALIGN_TOP_MID, 0, 12);

    s_status_lbl = lv_label_create(vu_card);
    lv_obj_set_style_text_font(s_status_lbl, &font_sarasa_18, 0);
    lv_obj_align(s_status_lbl, LV_ALIGN_TOP_LEFT, 0, 0);

    s_detail_lbl = lv_label_create(vu_card);
    lv_obj_set_style_text_font(s_detail_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_detail_lbl, ui_text_sub_color(), 0);
    lv_obj_align(s_detail_lbl, LV_ALIGN_TOP_LEFT, 0, 24);

    lv_obj_t *wave_box = lv_obj_create(vu_card);
    lv_obj_remove_style_all(wave_box);
    lv_obj_set_size(wave_box, 182, 46);
    lv_obj_set_flex_flow(wave_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wave_box, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_align(wave_box, LV_ALIGN_BOTTOM_MID, 0, 0);

    for (int i = 0; i < VU_BAR_COUNT; i++) {
        lv_obj_t *bar = lv_obj_create(wave_box);
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar, 9, 6);
        lv_obj_set_style_radius(bar, 4, 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        s_bars[i] = bar;
    }

    const char *labels[ACT_COUNT] = {
        i18n_str(STR_REC_ACT_REC),
        i18n_str(STR_REC_ACT_PLAY),
        i18n_str(STR_REC_ACT_CHIME),
        "",
    };
    for (int i = 0; i < ACT_COUNT; i++) {
        const int col = i % 2;
        const int row = i / 2;
        lv_obj_t *pill = ui_create_card(viewport, 99, 40, 10, 0);
        lv_obj_set_pos(pill, 17 + col * 107, 142 + row * 48);
        lv_obj_t *lbl = lv_label_create(pill);
        lv_label_set_text(lbl, labels[i]);
        lv_obj_set_style_text_font(lbl, &font_sarasa_14, 0);
        lv_obj_center(lbl);
        s_pills[i] = pill;
        s_pill_lbls[i] = lbl;
    }

    refresh_pills();
    recorder_ui_timer_cb(NULL);
    s_ui_timer = lv_timer_create(recorder_ui_timer_cb, 50, NULL);

    if (ui_is_audio_ready()) {
        s_cancel = false;
        s_stopped = xSemaphoreCreateBinary();
        if (!s_stopped || xTaskCreate(audio_worker, "rec_ui", 3072, NULL, 4, &s_task) != pdPASS) {
            if (s_stopped) {
                vSemaphoreDelete(s_stopped);
                s_stopped = NULL;
            }
            s_task = NULL;
            set_ui_state("WORKER ERR", "Task alloc", 0, 0xDC2626, false, false);
        }
    }

    ui_shell_set_footer_hint(i18n_str(STR_HINT_RECORDER));
}

static void recorder_exit(void) {
    if (s_ui_timer) {
        lv_timer_delete(s_ui_timer);
        s_ui_timer = NULL;
    }
    if (s_task) {
        s_cancel = true;
        s_stop_rec = true;
        xTaskNotify(s_task, REC_CMD_STOP, eSetValueWithOverwrite);
        if (s_stopped && xSemaphoreTake(s_stopped, pdMS_TO_TICKS(AUDIO_STOP_MS)) == pdTRUE) {
            vTaskDelete(s_task);
            s_task = NULL;
            vSemaphoreDelete(s_stopped);
            s_stopped = NULL;
        } else {
            ESP_LOGE(TAG, "Recorder worker stop timed out");
        }
    } else if (s_stopped) {
        vSemaphoreDelete(s_stopped);
        s_stopped = NULL;
    }

    free_clip_blocks();

    ui_shell_set_rec_indicator(false);
    s_status_lbl = NULL;
    s_detail_lbl = NULL;
    for (int i = 0; i < VU_BAR_COUNT; i++) s_bars[i] = NULL;
    for (int i = 0; i < ACT_COUNT; i++) {
        s_pills[i] = NULL;
        s_pill_lbls[i] = NULL;
    }
}

static void recorder_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev != BSP_BTN_CLICK) return;

    bool busy = false;
    bool recording = false;
    taskENTER_CRITICAL(&s_mux);
    busy = s_ui.busy;
    recording = s_ui.recording;
    taskEXIT_CRITICAL(&s_mux);

    if (s_vol_edit) {
        uint8_t vol = app_settings_get()->volume_pct;
        if (btn == BSP_BTN_UP) {
            vol = vol + 10U > 100U ? 100U : (uint8_t)(vol + 10U);
            app_settings_set_volume(vol);
            refresh_pills();
        } else if (btn == BSP_BTN_DOWN) {
            vol = vol <= 10U ? 10U : (uint8_t)(vol - 10U);
            app_settings_set_volume(vol);
            refresh_pills();
        } else if (btn == BSP_BTN_OK) {
            s_vol_edit = false;
            app_settings_save();
            refresh_pills();
        }
        return;
    }

    if (recording && btn == BSP_BTN_OK) {
        s_stop_rec = true;
        return;
    }

    if (btn == BSP_BTN_UP) {
        s_sel_act = (rec_action_t)((s_sel_act - 1 + ACT_COUNT) % ACT_COUNT);
        refresh_pills();
    } else if (btn == BSP_BTN_DOWN) {
        s_sel_act = (rec_action_t)((s_sel_act + 1) % ACT_COUNT);
        refresh_pills();
    } else if (btn == BSP_BTN_OK) {
        if (s_sel_act == ACT_VOL) {
            s_vol_edit = true;
            refresh_pills();
            return;
        }
        if (busy || !s_task || s_cancel) return;
        if (s_sel_act == ACT_REC) {
            xTaskNotify(s_task, REC_CMD_RECORD, eSetValueWithOverwrite);
        } else if (s_sel_act == ACT_PLAY) {
            xTaskNotify(s_task, REC_CMD_PLAY, eSetValueWithOverwrite);
        } else if (s_sel_act == ACT_CHIME) {
            xTaskNotify(s_task, REC_CMD_CHIME, eSetValueWithOverwrite);
        }
    }
}

static void recorder_preview(char *buf, size_t len) {
    if (ui_is_audio_ready()) {
        snprintf(buf, len, "%s %u%%", i18n_str(STR_HOME_VOL),
                 (unsigned)app_settings_get()->volume_pct);
    } else {
        snprintf(buf, len, "%s", i18n_str(STR_HOME_NA));
    }
}

const ui_app_desc_t g_app_recorder = {
    .id = "recorder",
    .title_id = STR_APP_RECORDER,
    .subtitle_id = STR_SUB_RECORDER,
    .icon = LV_SYMBOL_AUDIO,
    .badge_color = 0xFB7185,
    .enter = recorder_enter,
    .exit = recorder_exit,
    .on_key = recorder_on_key,
    .on_tick = NULL,
    .preview = recorder_preview,
};
