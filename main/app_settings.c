#include "app_settings.h"
#include "bsp_audio.h"
#include "bsp_display.h"
#include "esp_err.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "ui_app.h"
#include <stdbool.h>

static const char *TAG = "app_settings";
static const char *NVS_NS = "reliquary";

typedef struct {
    const char *name;
    uint32_t hex;
    uint32_t tint_hex;
} accent_preset_t;

static const accent_preset_t ACCENT_PRESETS[APP_ACCENT_COUNT] = {
    { "Teal",   0x5EEAD4, 0x163336 },
    { "Gold",   0xF5B942, 0x332712 },
    { "Coral",  0xFB7185, 0x361620 },
    { "Astral", 0x818CF8, 0x1E1F3D },
};

static const uint32_t AUTO_DIM_SECS[4] = { 0U, 30U, 60U, 120U };

static const app_settings_t DEFAULT_SETTINGS = {
    .backlight_pct = 90,
    .volume_pct = 75,
    .accent_idx = 0,
    .sysmon_mode = SYSMON_MODE_BOTH,
    .auto_dim_idx = 0,
};

static app_settings_t s_cfg;
static bool s_nvs_ready = false;

static uint8_t clamp_step10(uint8_t pct) {
    if (pct < 10U) return 10U;
    if (pct > 100U) return 100U;
    return pct;
}

static void validate_settings(app_settings_t *cfg) {
    cfg->backlight_pct = clamp_step10(cfg->backlight_pct);
    cfg->volume_pct = clamp_step10(cfg->volume_pct);
    if (cfg->accent_idx >= APP_ACCENT_COUNT) {
        cfg->accent_idx = 0;
    }
    if (cfg->sysmon_mode > SYSMON_MODE_BOTH) {
        cfg->sysmon_mode = SYSMON_MODE_BOTH;
    }
    if (cfg->auto_dim_idx >= 4U) {
        cfg->auto_dim_idx = 0;
    }
}

void app_settings_init(void) {
    s_cfg = DEFAULT_SETTINGS;

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Erasing NVS partition (%s)", esp_err_to_name(err));
        if (nvs_flash_erase() == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_flash_init failed: %s (using defaults)", esp_err_to_name(err));
        s_nvs_ready = false;
        return;
    }
    s_nvs_ready = true;

    nvs_handle_t h;
    err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "No saved NVS settings yet, using defaults");
        return;
    }

    uint8_t val = 0;
    if (nvs_get_u8(h, "bl", &val) == ESP_OK) s_cfg.backlight_pct = val;
    if (nvs_get_u8(h, "vol", &val) == ESP_OK) s_cfg.volume_pct = val;
    if (nvs_get_u8(h, "accent", &val) == ESP_OK) s_cfg.accent_idx = val;
    if (nvs_get_u8(h, "sysmon", &val) == ESP_OK) s_cfg.sysmon_mode = val;
    if (nvs_get_u8(h, "dim", &val) == ESP_OK) s_cfg.auto_dim_idx = val;
    nvs_close(h);

    validate_settings(&s_cfg);
    ESP_LOGI(TAG, "Loaded settings: bl=%u%% vol=%u%% accent=%s sysmon=%u dim=%lus",
             (unsigned)s_cfg.backlight_pct, (unsigned)s_cfg.volume_pct,
             app_settings_accent_name(s_cfg.accent_idx),
             (unsigned)s_cfg.sysmon_mode, (unsigned long)app_settings_auto_dim_sec());
}

const app_settings_t *app_settings_get(void) {
    return &s_cfg;
}

void app_settings_set_backlight(uint8_t pct) {
    s_cfg.backlight_pct = clamp_step10(pct);
    bsp_display_backlight(s_cfg.backlight_pct);
}

void app_settings_set_volume(uint8_t pct) {
    s_cfg.volume_pct = clamp_step10(pct);
    if (ui_is_audio_ready()) {
        bsp_audio_set_volume(s_cfg.volume_pct);
    }
}

void app_settings_set_accent(uint8_t idx) {
    s_cfg.accent_idx = (idx < APP_ACCENT_COUNT) ? idx : 0U;
}

void app_settings_set_sysmon(sysmon_mode_t mode) {
    s_cfg.sysmon_mode = (mode <= SYSMON_MODE_BOTH) ? (uint8_t)mode : (uint8_t)SYSMON_MODE_BOTH;
}

void app_settings_set_auto_dim(uint8_t idx) {
    s_cfg.auto_dim_idx = (idx < 4U) ? idx : 0U;
}

uint32_t app_settings_auto_dim_sec(void) {
    return AUTO_DIM_SECS[s_cfg.auto_dim_idx < 4U ? s_cfg.auto_dim_idx : 0U];
}

uint32_t app_settings_accent_hex(void) {
    return ACCENT_PRESETS[s_cfg.accent_idx < APP_ACCENT_COUNT ? s_cfg.accent_idx : 0U].hex;
}

uint32_t app_settings_accent_tint_hex(void) {
    return ACCENT_PRESETS[s_cfg.accent_idx < APP_ACCENT_COUNT ? s_cfg.accent_idx : 0U].tint_hex;
}

const char *app_settings_accent_name(uint8_t idx) {
    return ACCENT_PRESETS[idx < APP_ACCENT_COUNT ? idx : 0U].name;
}

void app_settings_save(void) {
    if (!s_nvs_ready) return;
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_open write failed: %s", esp_err_to_name(err));
        return;
    }
    nvs_set_u8(h, "bl", s_cfg.backlight_pct);
    nvs_set_u8(h, "vol", s_cfg.volume_pct);
    nvs_set_u8(h, "accent", s_cfg.accent_idx);
    nvs_set_u8(h, "sysmon", s_cfg.sysmon_mode);
    nvs_set_u8(h, "dim", s_cfg.auto_dim_idx);
    err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_commit failed: %s", esp_err_to_name(err));
    }
}

void app_settings_reset_defaults(void) {
    s_cfg = DEFAULT_SETTINGS;
    bsp_display_backlight(s_cfg.backlight_pct);
    if (ui_is_audio_ready()) {
        bsp_audio_set_volume(s_cfg.volume_pct);
    }
    app_settings_save();
}
