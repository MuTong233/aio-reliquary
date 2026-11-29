#include "app_settings.h"
#include "bsp_audio.h"
#include "bsp_display.h"
#include "esp_err.h"
#include "esp_log.h"
#include "i18n.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "time_fmt.h"
#include "ui_app.h"
#include <stdbool.h>

static const char *TAG = "app_settings";
static const char *NVS_NS = "reliquary";
static const char *USER_NVS_PART = "user_nvs";
static const char *DEFAULT_NVS_PART = "nvs";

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
static const uint32_t STATUS_CYCLE_SECS[APP_SB_CYCLE_COUNT] = { 0U, 4U, 8U };

static const app_settings_t DEFAULT_SETTINGS = {
    .backlight_pct = 90,
    .volume_pct = 75,
    .accent_idx = 0,
    .sysmon_mode = SYSMON_MODE_BOTH,
    .auto_dim_idx = 0,
    .dark_mode = 1,
    .clock_theme = 0,
    .language = 0,
    .time_24h = 1,
    .tz_offset_h = 0,
    .dst_enabled = 0,
    .ntp_auto = 1,
    .wifi_enabled = 0,
    .bt_enabled = 0,
    .status_bar_cycle = 1,
};

static app_settings_t s_cfg;
static bool s_nvs_ready = false;
static const char *s_part_name = "nvs";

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
    cfg->time_24h = cfg->time_24h ? 1U : 0U;
    cfg->tz_offset_h = time_fmt_clamp_tz(cfg->tz_offset_h);
    cfg->dst_enabled = cfg->dst_enabled ? 1U : 0U;
    cfg->ntp_auto = cfg->ntp_auto ? 1U : 0U;
    cfg->wifi_enabled = cfg->wifi_enabled ? 1U : 0U;
    cfg->bt_enabled = cfg->bt_enabled ? 1U : 0U;
    if (cfg->status_bar_cycle >= APP_SB_CYCLE_COUNT) cfg->status_bar_cycle = 1;
}

static bool load_from_partition(const char *part_name, app_settings_t *cfg) {
    nvs_handle_t h;
    if (nvs_open_from_partition(part_name, NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }
    uint8_t val = 0;
    int8_t i8val = 0;
    if (nvs_get_u8(h, "bl", &val) == ESP_OK) cfg->backlight_pct = val;
    if (nvs_get_u8(h, "vol", &val) == ESP_OK) cfg->volume_pct = val;
    if (nvs_get_u8(h, "accent", &val) == ESP_OK) cfg->accent_idx = val;
    if (nvs_get_u8(h, "sysmon", &val) == ESP_OK) cfg->sysmon_mode = val;
    if (nvs_get_u8(h, "dim", &val) == ESP_OK) cfg->auto_dim_idx = val;
    if (nvs_get_u8(h, "dark", &val) == ESP_OK) cfg->dark_mode = val;
    if (nvs_get_u8(h, "clkthm", &val) == ESP_OK) cfg->clock_theme = val;
    if (nvs_get_u8(h, "lang", &val) == ESP_OK) cfg->language = val;
    if (nvs_get_u8(h, "t24h", &val) == ESP_OK) cfg->time_24h = val;
    if (nvs_get_i8(h, "tz_h", &i8val) == ESP_OK) cfg->tz_offset_h = i8val;
    if (nvs_get_u8(h, "dst_en", &val) == ESP_OK) cfg->dst_enabled = val;
    if (nvs_get_u8(h, "ntp_auto", &val) == ESP_OK) cfg->ntp_auto = val;
    if (nvs_get_u8(h, "wifi_en", &val) == ESP_OK) cfg->wifi_enabled = val;
    if (nvs_get_u8(h, "bt_en", &val) == ESP_OK) cfg->bt_enabled = val;
    if (nvs_get_u8(h, "sb_cyc", &val) == ESP_OK) cfg->status_bar_cycle = val;
    nvs_close(h);
    return true;
}

void app_settings_init(void) {
    s_cfg = DEFAULT_SETTINGS;

    esp_err_t def_err = nvs_flash_init();
    if (def_err == ESP_ERR_NVS_NO_FREE_PAGES || def_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Erasing default NVS partition (%s)", esp_err_to_name(def_err));
        if (nvs_flash_erase() == ESP_OK) {
            def_err = nvs_flash_init();
        }
    }

    esp_err_t usr_err = nvs_flash_init_partition(USER_NVS_PART);
    if (usr_err == ESP_ERR_NVS_NO_FREE_PAGES || usr_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Erasing %s partition (%s)", USER_NVS_PART, esp_err_to_name(usr_err));
        if (nvs_flash_erase_partition(USER_NVS_PART) == ESP_OK) {
            usr_err = nvs_flash_init_partition(USER_NVS_PART);
        }
    }

    if (usr_err == ESP_OK) {
        s_part_name = USER_NVS_PART;
        s_nvs_ready = true;
    } else if (def_err == ESP_OK) {
        ESP_LOGW(TAG, "user_nvs unavailable (%s), falling back to nvs", esp_err_to_name(usr_err));
        s_part_name = DEFAULT_NVS_PART;
        s_nvs_ready = true;
    } else {
        ESP_LOGW(TAG, "NVS init failed (default=%s user=%s)",
                 esp_err_to_name(def_err), esp_err_to_name(usr_err));
        s_part_name = DEFAULT_NVS_PART;
        s_nvs_ready = false;
        return;
    }

    if (!load_from_partition(s_part_name, &s_cfg)) {
        if (s_part_name == USER_NVS_PART && def_err == ESP_OK &&
            load_from_partition(DEFAULT_NVS_PART, &s_cfg)) {
            validate_settings(&s_cfg);
            app_settings_save();
            ESP_LOGI(TAG, "Migrated settings from %s to %s", DEFAULT_NVS_PART, USER_NVS_PART);
        } else {
            ESP_LOGI(TAG, "No saved settings in %s yet, using defaults", s_part_name);
            return;
        }
    }

    validate_settings(&s_cfg);
    ESP_LOGI(TAG, "Loaded settings (%s): bl=%u%% vol=%u%% dark=%u clk=%u lang=%u 24h=%u",
             s_part_name, (unsigned)s_cfg.backlight_pct, (unsigned)s_cfg.volume_pct,
             (unsigned)s_cfg.dark_mode, (unsigned)s_cfg.clock_theme,
             (unsigned)s_cfg.language, (unsigned)s_cfg.time_24h);
}

const app_settings_t *app_settings_get(void) {
    return &s_cfg;
}

const char *app_settings_storage_partition(void) {
    return s_part_name;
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

void app_settings_set_time_24h(bool use_24h) {
    s_cfg.time_24h = use_24h ? 1U : 0U;
}

void app_settings_set_tz_offset(int8_t tz_offset_h) {
    s_cfg.tz_offset_h = time_fmt_clamp_tz(tz_offset_h);
}

void app_settings_set_dst_enabled(bool enabled) {
    s_cfg.dst_enabled = enabled ? 1U : 0U;
}

void app_settings_set_ntp_auto(bool enabled) {
    s_cfg.ntp_auto = enabled ? 1U : 0U;
}

void app_settings_set_wifi_enabled(bool enabled) {
    s_cfg.wifi_enabled = enabled ? 1U : 0U;
}

void app_settings_set_bt_enabled(bool enabled) {
    s_cfg.bt_enabled = enabled ? 1U : 0U;
}

void app_settings_set_status_bar_cycle(uint8_t idx) {
    s_cfg.status_bar_cycle = (idx < APP_SB_CYCLE_COUNT) ? idx : 1U;
}

uint32_t app_settings_auto_dim_sec(void) {
    return AUTO_DIM_SECS[s_cfg.auto_dim_idx < 4U ? s_cfg.auto_dim_idx : 0U];
}

uint32_t app_settings_status_cycle_sec(void) {
    return STATUS_CYCLE_SECS[s_cfg.status_bar_cycle < APP_SB_CYCLE_COUNT ? s_cfg.status_bar_cycle : 1U];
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
    esp_err_t err = nvs_open_from_partition(s_part_name, NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_open_from_partition(%s) write failed: %s",
                 s_part_name, esp_err_to_name(err));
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
    nvs_set_u8(h, "t24h", s_cfg.time_24h);
    nvs_set_i8(h, "tz_h", s_cfg.tz_offset_h);
    nvs_set_u8(h, "dst_en", s_cfg.dst_enabled);
    nvs_set_u8(h, "ntp_auto", s_cfg.ntp_auto);
    nvs_set_u8(h, "wifi_en", s_cfg.wifi_enabled);
    nvs_set_u8(h, "bt_en", s_cfg.bt_enabled);
    nvs_set_u8(h, "sb_cyc", s_cfg.status_bar_cycle);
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
