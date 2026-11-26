#pragma once

#include "esp_err.h"

typedef enum {
    BATTERY_STATE_INIT = 0,
    BATTERY_STATE_READY,
    BATTERY_STATE_NOT_FOUND,
} battery_state_t;

typedef struct {
    battery_state_t state;
    int soc;
    int mv;
    esp_err_t init_err;
} battery_snapshot_t;

esp_err_t battery_service_start(void);
void battery_service_get(battery_snapshot_t *out);
