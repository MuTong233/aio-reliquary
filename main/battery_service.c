#include "battery_service.h"
#include "bsp_battery.h"
#include "bsp_i2c.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdbool.h>

static const char *TAG = "bat_svc";

#define BATTERY_TASK_STACK_BYTES 3072
#define BATTERY_TASK_PRIORITY    3
#define BATTERY_POLL_MS          2000

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static battery_snapshot_t s_snap = {
    .state = BATTERY_STATE_INIT,
    .soc = -1,
    .mv = -1,
    .init_err = ESP_OK,
};
static TaskHandle_t s_task;

static void battery_set_snapshot(battery_state_t state, int soc, int mv, esp_err_t err) {
    taskENTER_CRITICAL(&s_mux);
    s_snap.state = state;
    s_snap.soc = soc;
    s_snap.mv = mv;
    s_snap.init_err = err;
    taskEXIT_CRITICAL(&s_mux);
}

static void battery_task(void *arg) {
    (void)arg;

    esp_err_t err = bsp_i2c_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "bsp_i2c_init failed: %s", esp_err_to_name(err));
        battery_set_snapshot(BATTERY_STATE_NOT_FOUND, -1, -1, err);
        s_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    err = bsp_battery_init();
    if (err != ESP_OK && err != ESP_ERR_TIMEOUT) {
        ESP_LOGW(TAG, "CW2017 unavailable: %s", esp_err_to_name(err));
        battery_set_snapshot(BATTERY_STATE_NOT_FOUND, -1, -1, err);
        s_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    bool logged_live = false;
    for (;;) {
        const int soc = bsp_battery_soc();
        const int mv = bsp_battery_mv();
        battery_set_snapshot(BATTERY_STATE_READY, soc, mv, err);

        if (!logged_live && soc >= 0 && mv >= 0) {
            ESP_LOGI(TAG, "CW2017 live: SOC=%d%%, %d mV", soc, mv);
            logged_live = true;
        }
        vTaskDelay(pdMS_TO_TICKS(BATTERY_POLL_MS));
    }
}

esp_err_t battery_service_start(void) {
    if (s_task) return ESP_OK;
    battery_set_snapshot(BATTERY_STATE_INIT, -1, -1, ESP_OK);
    if (xTaskCreate(battery_task, "battery", BATTERY_TASK_STACK_BYTES, NULL,
                    BATTERY_TASK_PRIORITY, &s_task) != pdPASS) {
        s_task = NULL;
        battery_set_snapshot(BATTERY_STATE_NOT_FOUND, -1, -1, ESP_ERR_NO_MEM);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void battery_service_get(battery_snapshot_t *out) {
    if (!out) return;
    taskENTER_CRITICAL(&s_mux);
    *out = s_snap;
    taskEXIT_CRITICAL(&s_mux);
}
