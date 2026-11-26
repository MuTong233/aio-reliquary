#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SYSMON_MODE_OFF = 0,
    SYSMON_MODE_PERF = 1,
    SYSMON_MODE_BOTH = 2,
} sysmon_mode_t;

typedef struct {
    uint8_t backlight_pct;   // 10..100, default 90
    uint8_t volume_pct;      // 10..100, default 75
    uint8_t accent_idx;      // 0..3, default 0 (Teal)
    uint8_t sysmon_mode;     // sysmon_mode_t, default SYSMON_MODE_BOTH
    uint8_t auto_dim_idx;    // 0=Off, 1=30s, 2=60s, 3=120s, default 0
    uint8_t dark_mode;       // 1=Dark (default), 0=Light
    uint8_t clock_theme;     // 0=Minimal, 1=Big Digital, 2=Analog, 3=Orbital
    uint8_t language;        // 0=EN (default), 1=ZH_CN, 2=JA
    uint8_t time_24h;        // 1=24h (default), 0=12h
    uint8_t wifi_enabled;    // 0=Off (default), 1=Placeholder stub enabled
    uint8_t bt_enabled;      // 0=Off (default), 1=Placeholder stub enabled
} app_settings_t;

#define APP_ACCENT_COUNT      4U
#define APP_CLOCK_THEME_COUNT 4U
#define APP_LANG_COUNT        3U

void app_settings_init(void);
const app_settings_t *app_settings_get(void);
const char *app_settings_storage_partition(void);

void app_settings_set_backlight(uint8_t pct);
void app_settings_set_volume(uint8_t pct);
void app_settings_set_accent(uint8_t idx);
void app_settings_set_sysmon(sysmon_mode_t mode);
void app_settings_set_auto_dim(uint8_t idx);
void app_settings_set_dark_mode(bool dark);
void app_settings_set_clock_theme(uint8_t idx);
void app_settings_set_language(uint8_t lang);
void app_settings_set_time_24h(bool use_24h);
void app_settings_set_wifi_enabled(bool enabled);
void app_settings_set_bt_enabled(bool enabled);

uint32_t app_settings_auto_dim_sec(void);
uint32_t app_settings_accent_hex(void);
uint32_t app_settings_accent_tint_hex(void);
const char *app_settings_accent_name(uint8_t idx);

void app_settings_save(void);
void app_settings_reset_defaults(void);
