#include "app_settings.h"
#include "battery_service.h"
#include "bsp_audio.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_i2c.h"
#include "esp_app_desc.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "lvgl.h"
#include "rtc_clock.h"
#include "ui_app.h"
#include <stdint.h>

static const char *TAG = "aio_reliquary";

typedef struct {
    bsp_btn_t btn;
    bsp_btn_ev_t ev;
    int mv;
} btn_msg_t;

static QueueHandle_t s_btn_queue;

// Runs inside shared esp_timer task: keep strictly non-blocking.
static void on_button_event(bsp_btn_t btn, bsp_btn_ev_t ev, void *user) {
    (void)user;
    if (!s_btn_queue) return;
    const btn_msg_t msg = {
        .btn = btn,
        .ev = ev,
        .mv = bsp_button_read_mv(),
    };
    (void)xQueueSend(s_btn_queue, &msg, 0);
}

static void btn_poll_timer_cb(lv_timer_t *timer) {
    (void)timer;
    if (!s_btn_queue) return;
    btn_msg_t msg;
    while (xQueueReceive(s_btn_queue, &msg, 0) == pdTRUE) {
        ui_shell_handle_key(msg.btn, msg.ev, msg.mv);
    }
}

static void tick_1s_timer_cb(lv_timer_t *timer) {
    (void)timer;
    ui_shell_tick_1s();
}

void app_main(void) {
    const esp_app_desc_t *desc = esp_app_get_description();
    ESP_LOGI(TAG, "Boot aio-reliquary v%s | IDF=%s | LVGL=%d.%d.%d | free_heap=%lu B",
             desc ? desc->version : "?",
             esp_get_idf_version(),
             LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH,
             (unsigned long)esp_get_free_heap_size());

    app_settings_init();
    rtc_clock_init();

    esp_err_t i2c_err = bsp_i2c_init();
    if (i2c_err == ESP_OK) {
        (void)bsp_i2c_scan();
    } else {
        ESP_LOGE(TAG, "bsp_i2c_init failed: %s", esp_err_to_name(i2c_err));
    }

    esp_err_t audio_err = (i2c_err == ESP_OK) ? bsp_audio_init() : i2c_err;
    ui_set_audio_ready(audio_err == ESP_OK);
    if (audio_err == ESP_OK) {
        bsp_audio_set_volume(app_settings_get()->volume_pct);
    } else {
        ESP_LOGW(TAG, "bsp_audio_init failed: %s", esp_err_to_name(audio_err));
    }

    esp_err_t err = bsp_display_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "bsp_display_init failed: %s", esp_err_to_name(err));
        return;
    }
    bsp_display_backlight(app_settings_get()->backlight_pct);

    if (!bsp_lvgl_init()) {
        ESP_LOGE(TAG, "bsp_lvgl_init failed");
        return;
    }

    s_btn_queue = xQueueCreate(16, sizeof(btn_msg_t));
    if (!s_btn_queue) {
        ESP_LOGE(TAG, "Failed to create button queue");
    } else if ((err = bsp_button_init(on_button_event, NULL)) != ESP_OK) {
        ESP_LOGE(TAG, "bsp_button_init failed: %s", esp_err_to_name(err));
    }

    if (bsp_lvgl_lock(1000)) {
        ui_shell_init();
        lv_timer_create(btn_poll_timer_cb, 20, NULL);
        lv_timer_create(tick_1s_timer_cb, 1000, NULL);
        bsp_lvgl_unlock();
    } else {
        ESP_LOGE(TAG, "bsp_lvgl_lock timeout");
    }

    err = battery_service_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "battery_service_start failed: %s", esp_err_to_name(err));
    }
}
