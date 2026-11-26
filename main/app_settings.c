#include "app_settings.h"
#include "bsp_audio.h"
#include "bsp_display.h"
#include "esp_err.h"
#include "esp_log.h"
#include "i18n.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "ui_app.h"
#include <stdbool.h>

static const char *TAG = "app_settings";
static const char *NVS_NS = "reliquary";

typedef struct {
    uint32_t dark_hex;
    uint32_t dark_tint;
    uint32_t light_hex;
    uint32_t light_tint;
} accent_preset_t;

static const accent_preset_t ACCENT_PRESETS[APP_ACCENT_COUNT] = {
    { 0x5EEAD4, 0x163336, 0x0D9488, 0xCCFBF1 }, /* Teal */
    { 0xF5B942, 0x332712, 0xD97706, 0xFEF3C7 }, /* Gold */
    { 0xFB7185, 0x361620, 0xE11D48, 0xFFE4E6 }, /* Coral */
    { 0x818CF8, 0x1E1F3D, 0x4F46E5, 0xE0E7FF }, /* Astral */
};

static const uint32_t AUTO_DIM_SECS[4] = { 0U, 30U, 60U, 120U };

static const app_settings_t DEFAULT_SETTINGS = {
    .backlight_pct = 90,
    .volume_pct = 75,
    .accent_idx = 0,
    .sysmon_mode = SYSMON_MODE_BOTH,
    .auto_dim_idx = 0,
    .dark_mode = 1,
    .clock_theme = 0,
    .language = 0,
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
    if (cfg->accent_idx >= APP_ACCENT_COUNT) cfg->accent_idx = 0;
    if (cfg->sysmon_mode > SYSMON_MODE_BOTH) cfg->sysmon_mode = SYSMON_MODE_BOTH;
    if (cfg->auto_dim_idx >= 4U) cfg->auto_dim_idx = 0;
    cfg->dark_mode = cfg->dark_mode ? 1U : 0U;
    if (cfg->clock_theme >= APP_CLOCK_THEME_COUNT) cfg->clock_theme = 0;
    if (cfg->language >= APP_LANG_COUNT) cfg->language = 0;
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
    if (nvs_get_u8(h, "dark", &val) == ESP_OK) s_cfg.dark_mode = val;
    if (nvs_get_u8(h, "clkthm", &val) == ESP_OK) s_cfg.clock_theme = val;
    if (nvs_get_u8(h, "lang", &val) == ESP_OK) s_cfg.language = val;
    nvs_close(h);

    validate_settings(&s_cfg);
    ESP_LOGI(TAG, "Loaded settings: bl=%u%% vol=%u%% dark=%u clk=%u lang=%u",
             (unsigned)s_cfg.backlight_pct, (unsigned)s_cfg.volume_pct,
             (unsigned)s_cfg.dark_mode, (unsigned)s_cfg.clock_theme,
             (unsigned)s_cfg.language);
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

void app_settings_set_dark_mode(bool dark) {
    s_cfg.dark_mode = dark ? 1U : 0U;
}

void app_settings_set_clock_theme(uint8_t idx) {
    s_cfg.clock_theme = (idx < APP_CLOCK_THEME_COUNT) ? idx : 0U;
}

void app_settings_set_language(uint8_t lang) {
    s_cfg.language = (lang < APP_LANG_COUNT) ? lang : 0U;
}

uint32_t app_settings_auto_dim_sec(void) {
    return AUTO_DIM_SECS[s_cfg.auto_dim_idx < 4U ? s_cfg.auto_dim_idx : 0U];
}

uint32_t app_settings_accent_hex(void) {
    const uint8_t idx = s_cfg.accent_idx < APP_ACCENT_COUNT ? s_cfg.accent_idx : 0U;
    return s_cfg.dark_mode ? ACCENT_PRESETS[idx].dark_hex : ACCENT_PRESETS[idx].light_hex;
}

uint32_t app_settings_accent_tint_hex(void) {
    const uint8_t idx = s_cfg.accent_idx < APP_ACCENT_COUNT ? s_cfg.accent_idx : 0U;
    return s_cfg.dark_mode ? ACCENT_PRESETS[idx].dark_tint : ACCENT_PRESETS[idx].light_tint;
}

const char *app_settings_accent_name(uint8_t idx) {
    static const str_id_t ids[APP_ACCENT_COUNT] = {
        STR_ACCENT_TEAL,
        STR_ACCENT_GOLD,
        STR_ACCENT_CORAL,
        STR_ACCENT_ASTRAL,
    };
    return i18n_str(ids[idx < APP_ACCENT_COUNT ? idx : 0U]);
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
    nvs_set_u8(h, "dark", s_cfg.dark_mode);
    nvs_set_u8(h, "clkthm", s_cfg.clock_theme);
    nvs_set_u8(h, "lang", s_cfg.language);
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
