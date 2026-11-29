#include "net_service.h"
#include "app_settings.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "rtc_clock.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "net_svc";
static const char *NET_NVS_NS = "net";

#define NET_MAX_RETRIES 5

static SemaphoreHandle_t s_lock = NULL;
static bool s_stack_inited = false;
static bool s_wifi_inited = false;
static bool s_wifi_started = false;
static bool s_sntp_inited = false;

static net_wifi_state_t s_wifi_state = NET_WIFI_OFF;
static net_ntp_state_t s_ntp_state = NET_NTP_IDLE;
static char s_ssid[33];
static char s_pass[65];
static uint8_t s_ipv4[4];
static char s_ip_str[16] = "--";
static int s_retries = 0;
static bool s_want_connect = false;
static bool s_pending_apply = false;

static void lock_net(void) {
    if (s_lock) (void)xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock_net(void) {
    if (s_lock) (void)xSemaphoreGive(s_lock);
}

static void load_creds_from_nvs(void) {
    memset(s_ssid, 0, sizeof(s_ssid));
    memset(s_pass, 0, sizeof(s_pass));
    const char *part = app_settings_storage_partition();
    nvs_handle_t h;
    if (nvs_open_from_partition(part, NET_NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    size_t slen = sizeof(s_ssid);
    if (nvs_get_str(h, "ssid", s_ssid, &slen) != ESP_OK) {
        s_ssid[0] = '\0';
    }
    size_t plen = sizeof(s_pass);
    if (nvs_get_str(h, "pass", s_pass, &plen) != ESP_OK) {
        s_pass[0] = '\0';
    }
    nvs_close(h);
}

static void save_creds_to_nvs(void) {
    const char *part = app_settings_storage_partition();
    nvs_handle_t h;
    esp_err_t err = nvs_open_from_partition(part, NET_NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_open(%s/%s) failed: %s", part, NET_NVS_NS, esp_err_to_name(err));
        return;
    }
    if (s_ssid[0] != '\0') {
        (void)nvs_set_str(h, "ssid", s_ssid);
        (void)nvs_set_str(h, "pass", s_pass);
    } else {
        (void)nvs_erase_key(h, "ssid");
        (void)nvs_erase_key(h, "pass");
    }
    (void)nvs_commit(h);
    nvs_close(h);
}

static void on_sntp_sync(struct timeval *tv) {
    if (!tv) return;
    rtc_clock_set_epoch((int64_t)tv->tv_sec, true);
    lock_net();
    s_ntp_state = NET_NTP_SYNCED;
    unlock_net();
    ESP_LOGI(TAG, "NTP calibrated RTC epoch=%lld", (long long)tv->tv_sec);
}

static void trigger_sntp_locked(void) {
    if (s_sntp_inited) {
        esp_netif_sntp_deinit();
        s_sntp_inited = false;
    }
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        3, ESP_SNTP_SERVER_LIST("pool.ntp.org", "time.cloudflare.com", "ntp.aliyun.com"));
    cfg.sync_cb = on_sntp_sync;
    cfg.start = true;
    cfg.wait_for_sync = false;

    esp_err_t err = esp_netif_sntp_init(&cfg);
    if (err == ESP_OK) {
        s_sntp_inited = true;
        s_ntp_state = NET_NTP_SYNCING;
        ESP_LOGI(TAG, "SNTP query started");
    } else {
        s_ntp_state = NET_NTP_FAILED;
        ESP_LOGW(TAG, "esp_netif_sntp_init failed: %s", esp_err_to_name(err));
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t base,
                               int32_t event_id, void *event_data) {
    (void)arg;
    if (base == WIFI_EVENT) {
        if (event_id == WIFI_EVENT_STA_START) {
            lock_net();
            const bool can_connect = s_want_connect && (s_ssid[0] != '\0');
            if (can_connect) {
                s_wifi_state = NET_WIFI_CONNECTING;
            } else {
                s_wifi_state = NET_WIFI_IDLE;
            }
            unlock_net();
            if (can_connect) {
                (void)esp_wifi_connect();
            }
        } else if (event_id == WIFI_EVENT_STA_DISCONNECTED) {
            lock_net();
            memset(s_ipv4, 0, sizeof(s_ipv4));
            snprintf(s_ip_str, sizeof(s_ip_str), "--");
            if (!s_want_connect || !s_wifi_started) {
                s_wifi_state = s_wifi_started ? NET_WIFI_IDLE : NET_WIFI_OFF;
                unlock_net();
                return;
            }
            if (s_retries < NET_MAX_RETRIES) {
                s_retries++;
                s_wifi_state = NET_WIFI_CONNECTING;
                unlock_net();
                ESP_LOGI(TAG, "Wi-Fi retry %d/%d", s_retries, NET_MAX_RETRIES);
                (void)esp_wifi_connect();
            } else {
                s_wifi_state = NET_WIFI_FAILED;
                unlock_net();
                ESP_LOGW(TAG, "Wi-Fi connect failed after %d attempts", NET_MAX_RETRIES);
            }
        } else if (event_id == WIFI_EVENT_STA_STOP) {
            lock_net();
            s_wifi_started = false;
            s_wifi_state = NET_WIFI_OFF;
            memset(s_ipv4, 0, sizeof(s_ipv4));
            snprintf(s_ip_str, sizeof(s_ip_str), "--");
            unlock_net();
        }
    } else if (base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ev = (const ip_event_got_ip_t *)event_data;
        lock_net();
        if (ev) {
            const uint32_t addr = ev->ip_info.ip.addr;
            s_ipv4[0] = (uint8_t)(addr & 0xFFU);
            s_ipv4[1] = (uint8_t)((addr >> 8) & 0xFFU);
            s_ipv4[2] = (uint8_t)((addr >> 16) & 0xFFU);
            s_ipv4[3] = (uint8_t)((addr >> 24) & 0xFFU);
            snprintf(s_ip_str, sizeof(s_ip_str), "%u.%u.%u.%u",
                     s_ipv4[0], s_ipv4[1], s_ipv4[2], s_ipv4[3]);
        }
        s_retries = 0;
        s_wifi_state = NET_WIFI_CONNECTED;
        const bool do_auto = (app_settings_get()->ntp_auto != 0U);
        if (do_auto) {
            trigger_sntp_locked();
        }
        unlock_net();
        ESP_LOGI(TAG, "Wi-Fi got IP: %s", s_ip_str);
    }
}

static bool ensure_wifi_driver_locked(void) {
    if (!s_stack_inited) {
        esp_err_t err = esp_netif_init();
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            ESP_LOGE(TAG, "esp_netif_init failed: %s", esp_err_to_name(err));
            return false;
        }
        err = esp_event_loop_create_default();
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            ESP_LOGE(TAG, "esp_event_loop_create_default failed: %s", esp_err_to_name(err));
            return false;
        }
        if (!esp_netif_create_default_wifi_sta()) {
            ESP_LOGE(TAG, "esp_netif_create_default_wifi_sta failed");
            return false;
        }
        (void)esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                  wifi_event_handler, NULL, NULL);
        (void)esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                  wifi_event_handler, NULL, NULL);
        s_stack_inited = true;
    }

    if (!s_wifi_inited) {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        esp_err_t err = esp_wifi_init(&cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_wifi_init failed: %s (free_heap=%lu B)",
                     esp_err_to_name(err), (unsigned long)esp_get_free_heap_size());
            return false;
        }
        (void)esp_wifi_set_storage(WIFI_STORAGE_RAM);
        (void)esp_wifi_set_mode(WIFI_MODE_STA);
        (void)esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
        s_wifi_inited = true;
        ESP_LOGI(TAG, "Wi-Fi driver ready (free_heap=%lu B)",
                 (unsigned long)esp_get_free_heap_size());
    }
    return true;
}

static void apply_sta_config_locked(void) {
    if (!s_wifi_inited) return;
    wifi_config_t wcfg = {0};
    if (s_ssid[0] != '\0') {
        const size_t slen = strlen(s_ssid);
        const size_t plen = strlen(s_pass);
        memcpy(wcfg.sta.ssid, s_ssid, slen <= sizeof(wcfg.sta.ssid) ? slen : sizeof(wcfg.sta.ssid));
        memcpy(wcfg.sta.password, s_pass, plen <= sizeof(wcfg.sta.password) ? plen : sizeof(wcfg.sta.password));
        wcfg.sta.threshold.authmode = (s_pass[0] != '\0') ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        wcfg.sta.pmf_cfg.capable = true;
        wcfg.sta.pmf_cfg.required = false;
    }
    (void)esp_wifi_set_config(WIFI_IF_STA, &wcfg);
}

void net_service_init(void) {
    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
    }
    lock_net();
    load_creds_from_nvs();
    s_wifi_state = NET_WIFI_OFF;
    s_ntp_state = rtc_clock_is_ntp_synced() ? NET_NTP_SYNCED : NET_NTP_IDLE;
    const bool enable = (app_settings_get()->wifi_enabled != 0U);
    unlock_net();

    ESP_LOGI(TAG, "Initialized (wifi_en=%d, ssid='%s')",
             (int)enable, s_ssid[0] ? s_ssid : "<unset>");
    if (enable) {
        net_service_set_wifi_enabled(true);
    }
}

void net_service_set_wifi_enabled(bool enabled) {
    app_settings_set_wifi_enabled(enabled);

    lock_net();
    if (!enabled) {
        s_pending_apply = false;
        s_want_connect = false;
        s_retries = 0;
        if (s_sntp_inited) {
            esp_netif_sntp_deinit();
            s_sntp_inited = false;
        }
        if (s_wifi_started) {
            (void)esp_wifi_disconnect();
            (void)esp_wifi_stop();
            s_wifi_started = false;
        }
        if (s_wifi_inited) {
            (void)esp_wifi_deinit();
            s_wifi_inited = false;
        }
        s_wifi_state = NET_WIFI_OFF;
        memset(s_ipv4, 0, sizeof(s_ipv4));
        snprintf(s_ip_str, sizeof(s_ip_str), "--");
        unlock_net();
        ESP_LOGI(TAG, "Wi-Fi disabled & deinitialized (free_heap=%lu B)",
                 (unsigned long)esp_get_free_heap_size());
        return;
    }

    if (!ensure_wifi_driver_locked()) {
        s_wifi_state = NET_WIFI_FAILED;
        unlock_net();
        return;
    }

    apply_sta_config_locked();
    s_retries = 0;
    s_want_connect = (s_ssid[0] != '\0');
    if (!s_wifi_started) {
        esp_err_t err = esp_wifi_start();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_wifi_start failed: %s", esp_err_to_name(err));
            s_wifi_state = NET_WIFI_FAILED;
            unlock_net();
            return;
        }
        s_wifi_started = true;
    } else if (s_want_connect) {
        s_wifi_state = NET_WIFI_CONNECTING;
        (void)esp_wifi_disconnect();
        (void)esp_wifi_connect();
    } else {
        s_wifi_state = NET_WIFI_IDLE;
    }
    unlock_net();
    ESP_LOGI(TAG, "Wi-Fi enabled (has_creds=%d)", (int)(s_ssid[0] != '\0'));
}

bool net_service_set_credentials(const char *ssid, const char *pass,
                                 bool connect_now, bool enable_wifi) {
    if (!ssid || ssid[0] == '\0' || strlen(ssid) > 32U) return false;
    if (pass && strlen(pass) > 64U) return false;

    lock_net();
    memset(s_ssid, 0, sizeof(s_ssid));
    memset(s_pass, 0, sizeof(s_pass));
    snprintf(s_ssid, sizeof(s_ssid), "%s", ssid);
    if (pass) {
        snprintf(s_pass, sizeof(s_pass), "%s", pass);
    }
    save_creds_to_nvs();
    s_retries = 0;

    if (enable_wifi) {
        app_settings_set_wifi_enabled(true);
        app_settings_save();
    }

    const bool should_start = enable_wifi || (app_settings_get()->wifi_enabled != 0U);
    if (should_start && connect_now) {
        s_pending_apply = true;
        s_want_connect = true;
        s_wifi_state = NET_WIFI_CONNECTING;
    }
    unlock_net();
    ESP_LOGI(TAG, "Saved Wi-Fi credentials for SSID='%s' (pending_apply=%d)",
             s_ssid, (int)(should_start && connect_now));
    return true;
}

void net_service_poll_1s(void) {
    lock_net();
    if (!s_pending_apply) {
        unlock_net();
        return;
    }
    s_pending_apply = false;

    if (!s_want_connect || s_ssid[0] == '\0') {
        s_wifi_state = s_wifi_started ? NET_WIFI_IDLE : NET_WIFI_OFF;
        unlock_net();
        return;
    }

    if (!ensure_wifi_driver_locked()) {
        s_wifi_state = NET_WIFI_FAILED;
        unlock_net();
        return;
    }
    apply_sta_config_locked();
    if (!s_wifi_started) {
        esp_err_t err = esp_wifi_start();
        if (err == ESP_OK) {
            s_wifi_started = true;
            s_wifi_state = NET_WIFI_CONNECTING;
        } else {
            ESP_LOGE(TAG, "Deferred esp_wifi_start failed: %s", esp_err_to_name(err));
            s_wifi_state = NET_WIFI_FAILED;
        }
    } else {
        s_wifi_state = NET_WIFI_CONNECTING;
        (void)esp_wifi_disconnect();
        (void)esp_wifi_connect();
    }
    unlock_net();
}

void net_service_clear_credentials(void) {
    lock_net();
    s_want_connect = false;
    memset(s_ssid, 0, sizeof(s_ssid));
    memset(s_pass, 0, sizeof(s_pass));
    save_creds_to_nvs();
    if (s_wifi_started) {
        (void)esp_wifi_disconnect();
        s_wifi_state = NET_WIFI_IDLE;
    }
    memset(s_ipv4, 0, sizeof(s_ipv4));
    snprintf(s_ip_str, sizeof(s_ip_str), "--");
    unlock_net();
    ESP_LOGI(TAG, "Cleared Wi-Fi credentials");
}

bool net_service_sync_ntp_now(void) {
    lock_net();
    if (s_wifi_state != NET_WIFI_CONNECTED) {
        s_ntp_state = NET_NTP_NO_WIFI;
        unlock_net();
        return false;
    }
    trigger_sntp_locked();
    const bool ok = (s_ntp_state == NET_NTP_SYNCING);
    unlock_net();
    return ok;
}

void net_service_get_status(net_status_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    lock_net();
    out->wifi_state = s_wifi_state;
    out->ntp_state = s_ntp_state;
    out->has_creds = (s_ssid[0] != '\0');
    snprintf(out->ssid, sizeof(out->ssid), "%s", s_ssid);
    memcpy(out->ipv4, s_ipv4, sizeof(out->ipv4));
    snprintf(out->ip_str, sizeof(out->ip_str), "%s", s_ip_str);
    out->last_ntp_epoch = rtc_clock_last_sync_epoch();
    if (s_wifi_state == NET_WIFI_CONNECTED && s_ntp_state == NET_NTP_NO_WIFI) {
        out->ntp_state = rtc_clock_is_ntp_synced() ? NET_NTP_SYNCED : NET_NTP_IDLE;
    }
    unlock_net();

    if (out->wifi_state == NET_WIFI_CONNECTED) {
        wifi_ap_record_t ap = {0};
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
            out->rssi = ap.rssi;
        }
    }
}
