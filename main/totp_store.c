#include "totp_store.h"
#include "app_settings.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "totp_store";
static const char *TOTP_NVS_NS = "totp";

static SemaphoreHandle_t s_lock = NULL;
static totp_account_t s_accounts[TOTP_MAX_ACCOUNTS];
static size_t s_count = 0U;
static bool s_is_demo = true;
static uint32_t s_generation = 1U;

static void lock_store(void) {
    if (s_lock) (void)xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock_store(void) {
    if (s_lock) (void)xSemaphoreGive(s_lock);
}

static void make_key(size_t idx, char out[8]) {
    snprintf(out, 8, "a%u", (unsigned)idx);
}

static void seed_defaults(void) {
    static const totp_account_t DEMO[3] = {
        {
            .issuer = "GitHub",
            .account = "demo@rfc6238",
            .secret = "12345678901234567890",
            .secret_len = 20U,
            .digits = 6U,
            .step_sec = 30U,
        },
        {
            .issuer = "Cloud",
            .account = "ops@reliquary",
            .secret = "AIO-RELIQUARY-DEMO-1",
            .secret_len = 20U,
            .digits = 6U,
            .step_sec = 30U,
        },
        {
            .issuer = "Vault",
            .account = "key@local",
            .secret = "RELIQUARY-2FA-TEST-2",
            .secret_len = 20U,
            .digits = 6U,
            .step_sec = 30U,
        },
    };
    memset(s_accounts, 0, sizeof(s_accounts));
    memcpy(s_accounts, DEMO, sizeof(DEMO));
    s_count = 3U;
    s_is_demo = true;
}

static void save_unlocked(void) {
    const char *part = app_settings_storage_partition();
    nvs_handle_t h;
    esp_err_t err = nvs_open_from_partition(part, TOTP_NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_open(%s/%s) failed: %s", part, TOTP_NVS_NS, esp_err_to_name(err));
        return;
    }

    (void)nvs_set_u8(h, "inited", 1U);
    (void)nvs_set_u8(h, "demo", s_is_demo ? 1U : 0U);
    (void)nvs_set_u8(h, "count", (uint8_t)s_count);

    for (size_t i = 0; i < TOTP_MAX_ACCOUNTS; i++) {
        char key[8];
        make_key(i, key);
        if (i < s_count) {
            totp_account_t clean = {0};
            memcpy(&clean, &s_accounts[i], sizeof(clean));
            clean.issuer[TOTP_ISSUER_MAX - 1U] = '\0';
            clean.account[TOTP_ACCOUNT_MAX - 1U] = '\0';
            (void)nvs_set_blob(h, key, &clean, sizeof(clean));
        } else {
            (void)nvs_erase_key(h, key);
        }
    }

    err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_commit failed: %s", esp_err_to_name(err));
    }
}

void totp_store_init(void) {
    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
    }
    lock_store();

    const char *part = app_settings_storage_partition();
    nvs_handle_t h;
    bool loaded = false;

    if (nvs_open_from_partition(part, TOTP_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        uint8_t inited = 0U;
        if (nvs_get_u8(h, "inited", &inited) == ESP_OK && inited == 1U) {
            uint8_t demo = 0U;
            uint8_t cnt = 0U;
            (void)nvs_get_u8(h, "demo", &demo);
            (void)nvs_get_u8(h, "count", &cnt);
            if (cnt > TOTP_MAX_ACCOUNTS) cnt = TOTP_MAX_ACCOUNTS;

            memset(s_accounts, 0, sizeof(s_accounts));
            size_t valid_cnt = 0U;
            for (size_t i = 0; i < (size_t)cnt; i++) {
                char key[8];
                make_key(i, key);
                totp_account_t tmp = {0};
                size_t sz = sizeof(tmp);
                if (nvs_get_blob(h, key, &tmp, &sz) == ESP_OK &&
                    sz == sizeof(tmp) &&
                    tmp.secret_len > 0U && tmp.secret_len <= TOTP_SECRET_MAX) {
                    tmp.issuer[TOTP_ISSUER_MAX - 1U] = '\0';
                    tmp.account[TOTP_ACCOUNT_MAX - 1U] = '\0';
                    if (tmp.digits < 4U || tmp.digits > 8U) tmp.digits = 6U;
                    if (tmp.step_sec == 0U) tmp.step_sec = 30U;
                    s_accounts[valid_cnt++] = tmp;
                }
            }
            s_count = valid_cnt;
            s_is_demo = (demo != 0U);
            loaded = true;
        }
        nvs_close(h);
    }

    if (!loaded) {
        seed_defaults();
        save_unlocked();
        ESP_LOGI(TAG, "Seeded %u demo TOTP accounts into %s", (unsigned)s_count, part);
    } else {
        ESP_LOGI(TAG, "Loaded %u TOTP accounts (%s, demo=%u)",
                 (unsigned)s_count, part, (unsigned)s_is_demo);
    }

    s_generation++;
    unlock_store();
}

size_t totp_store_count(void) {
    lock_store();
    const size_t n = s_count;
    unlock_store();
    return n;
}

bool totp_store_is_demo(void) {
    lock_store();
    const bool d = s_is_demo;
    unlock_store();
    return d;
}

uint32_t totp_store_generation(void) {
    lock_store();
    const uint32_t g = s_generation;
    unlock_store();
    return g;
}

bool totp_store_get(size_t idx, totp_account_t *out) {
    if (!out) return false;
    lock_store();
    if (idx >= s_count) {
        unlock_store();
        return false;
    }
    *out = s_accounts[idx];
    unlock_store();
    return true;
}

bool totp_store_upsert(const totp_account_t *acct) {
    if (!acct || acct->secret_len == 0U || acct->secret_len > TOTP_SECRET_MAX) {
        return false;
    }

    totp_account_t clean = {0};
    snprintf(clean.issuer, sizeof(clean.issuer), "%s",
             (acct->issuer[0] != '\0') ? acct->issuer : "Account");
    snprintf(clean.account, sizeof(clean.account), "%s", acct->account);
    memcpy(clean.secret, acct->secret, acct->secret_len);
    clean.secret_len = acct->secret_len;
    clean.digits = (acct->digits >= 4U && acct->digits <= 8U) ? acct->digits : 6U;
    clean.step_sec = (acct->step_sec >= 5U && acct->step_sec <= 300U) ? acct->step_sec : 30U;

    lock_store();
    size_t target = s_count;
    for (size_t i = 0; i < s_count; i++) {
        if (strncmp(s_accounts[i].issuer, clean.issuer, TOTP_ISSUER_MAX) == 0 &&
            strncmp(s_accounts[i].account, clean.account, TOTP_ACCOUNT_MAX) == 0) {
            target = i;
            break;
        }
    }
    if (target >= TOTP_MAX_ACCOUNTS) {
        unlock_store();
        return false;
    }
    s_accounts[target] = clean;
    if (target == s_count) {
        s_count++;
    }
    s_is_demo = false;
    save_unlocked();
    s_generation++;
    unlock_store();
    ESP_LOGI(TAG, "Upserted TOTP issuer='%s' (count=%u)", clean.issuer, (unsigned)s_count);
    return true;
}

bool totp_store_delete(size_t idx) {
    lock_store();
    if (idx >= s_count) {
        unlock_store();
        return false;
    }
    for (size_t i = idx; i + 1U < s_count; i++) {
        s_accounts[i] = s_accounts[i + 1U];
    }
    s_count--;
    memset(&s_accounts[s_count], 0, sizeof(s_accounts[s_count]));
    s_is_demo = false;
    save_unlocked();
    s_generation++;
    unlock_store();
    return true;
}

void totp_store_clear_all(void) {
    lock_store();
    memset(s_accounts, 0, sizeof(s_accounts));
    s_count = 0U;
    s_is_demo = false;
    save_unlocked();
    s_generation++;
    unlock_store();
}
