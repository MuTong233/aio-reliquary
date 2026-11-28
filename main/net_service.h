#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    NET_WIFI_OFF = 0,
    NET_WIFI_IDLE,
    NET_WIFI_CONNECTING,
    NET_WIFI_CONNECTED,
    NET_WIFI_FAILED,
} net_wifi_state_t;

typedef enum {
    NET_NTP_IDLE = 0,
    NET_NTP_SYNCING,
    NET_NTP_SYNCED,
    NET_NTP_FAILED,
    NET_NTP_NO_WIFI,
} net_ntp_state_t;

typedef struct {
    net_wifi_state_t wifi_state;
    net_ntp_state_t ntp_state;
    bool has_creds;
    char ssid[33];
    uint8_t ipv4[4];
    char ip_str[16];
    int8_t rssi;
    int64_t last_ntp_epoch;
} net_status_t;

void net_service_init(void);
void net_service_poll_1s(void);
void net_service_set_wifi_enabled(bool enabled);
bool net_service_set_credentials(const char *ssid, const char *pass,
                                 bool connect_now, bool enable_wifi);
void net_service_clear_credentials(void);
bool net_service_sync_ntp_now(void);
void net_service_get_status(net_status_t *out);
