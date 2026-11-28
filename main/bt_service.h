#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    BT_STATE_OFF = 0,
    BT_STATE_ADVERTISING,
    BT_STATE_CONNECTED,
    BT_STATE_AUTHED,
} bt_conn_state_t;

typedef struct {
    bt_conn_state_t state;
    char dev_name[20];
    char sn[16];
    uint16_t cmd_count;
} bt_status_t;

void bt_service_init(void);
void bt_service_set_enabled(bool enabled);
void bt_service_get_status(bt_status_t *out);
void bt_service_refresh_beacon(void);
