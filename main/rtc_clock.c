#include "rtc_clock.h"
#include "app_settings.h"
#include "esp_log.h"
#include "nvs.h"
#include "time_fmt.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

static const char *TAG = "rtc_clock";
static const char *RTC_NVS_NS = "rtc";

#define RTC_MIN_VALID_EPOCH 1700000000LL
#define RTC_SAVE_PERIOD_SEC 300U

static bool s_manual_set;
static bool s_ntp_synced;
static int64_t s_last_sync_epoch;
static uint32_t s_save_tick_cnt;

static int parse_month(const char *mmm) {
    static const char *months[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
    };
    for (int i = 0; i < 12; i++) {
        if (strncmp(mmm, months[i], 3) == 0) return i;
    }
    return 0;
}

int rtc_days_in_month(int year, int month) {
    static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1) month = 1;
    if (month > 12) month = 12;
    int d = days[month - 1];
    if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0))) {
        d = 29;
    }
    return d;
}

static time_t parse_build_epoch(void) {
    char mmm[4] = {0};
    int day = 1;
    int year = 2026;
    int hour = 0;
    int min = 0;
    int sec = 0;

    if (sscanf(__DATE__, "%3s %d %d", mmm, &day, &year) != 3) {
        year = 2026;
        day = 1;
    }
    if (sscanf(__TIME__, "%d:%d:%d", &hour, &min, &sec) != 3) {
        hour = 0;
        min = 0;
        sec = 0;
    }

    struct tm tm_val = {
        .tm_sec = sec,
        .tm_min = min,
        .tm_hour = hour,
        .tm_mday = day,
        .tm_mon = parse_month(mmm),
        .tm_year = year - 1900,
        .tm_isdst = -1,
    };
    time_t epoch = mktime(&tm_val);
    if (epoch < 0) {
        epoch = (time_t)RTC_MIN_VALID_EPOCH;
    }
    return epoch;
}

void rtc_clock_apply_tz(void) {
    const app_settings_t *cfg = app_settings_get();
    char tz_buf[16];
    time_fmt_posix_tz(cfg->tz_offset_h, cfg->dst_enabled != 0U, tz_buf, sizeof(tz_buf));
    setenv("TZ", tz_buf, 1);
    tzset();
    ESP_LOGI(TAG, "Applied timezone %s (UTC%+d, DST=%u)",
             tz_buf, (int)cfg->tz_offset_h, (unsigned)cfg->dst_enabled);
}

void rtc_clock_save(void) {
    const char *part = app_settings_storage_partition();
    const time_t now = time(NULL);
    if ((long long)now < RTC_MIN_VALID_EPOCH) return;

    nvs_handle_t h;
    esp_err_t err = nvs_open_from_partition(part, RTC_NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "rtc save open(%s) failed: %s", part, esp_err_to_name(err));
        return;
    }
    nvs_set_i64(h, "epoch", (int64_t)now);
    nvs_set_u8(h, "manual", s_manual_set ? 1U : 0U);
    nvs_set_u8(h, "ntp_ok", s_ntp_synced ? 1U : 0U);
    nvs_set_i64(h, "ntp_ts", s_last_sync_epoch);
    err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "rtc save commit failed: %s", esp_err_to_name(err));
    }
}

void rtc_clock_init(void) {
    rtc_clock_apply_tz();

    const char *part = app_settings_storage_partition();
    int64_t saved_epoch = 0;
    uint8_t saved_manual = 0;
    uint8_t saved_ntp_ok = 0;
    int64_t saved_ntp_ts = 0;
    bool has_saved = false;

    nvs_handle_t h;
    if (nvs_open_from_partition(part, RTC_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_i64(h, "epoch", &saved_epoch) == ESP_OK &&
            saved_epoch >= RTC_MIN_VALID_EPOCH) {
            has_saved = true;
            (void)nvs_get_u8(h, "manual", &saved_manual);
            (void)nvs_get_u8(h, "ntp_ok", &saved_ntp_ok);
            (void)nvs_get_i64(h, "ntp_ts", &saved_ntp_ts);
        }
        nvs_close(h);
    }

    time_t now = time(NULL);
    if ((long long)now >= RTC_MIN_VALID_EPOCH) {
        if (has_saved) {
            s_manual_set = (saved_manual != 0U);
            s_ntp_synced = (saved_ntp_ok != 0U);
            s_last_sync_epoch = saved_ntp_ts;
        }
        ESP_LOGI(TAG, "Internal RTC preserved across reset (epoch=%lld, manual=%d, ntp=%d)",
                 (long long)now, (int)s_manual_set, (int)s_ntp_synced);
        return;
    }

    const time_t build_epoch = parse_build_epoch();
    if (has_saved && (saved_manual != 0U || saved_ntp_ok != 0U || saved_epoch >= (int64_t)build_epoch)) {
        struct timeval tv = { .tv_sec = (time_t)saved_epoch, .tv_usec = 0 };
        settimeofday(&tv, NULL);
        s_manual_set = (saved_manual != 0U);
        s_ntp_synced = (saved_ntp_ok != 0U);
        s_last_sync_epoch = saved_ntp_ts;
        ESP_LOGI(TAG, "Restored RTC from %s (epoch=%lld, manual=%d, ntp=%d)",
                 part, (long long)saved_epoch, (int)s_manual_set, (int)s_ntp_synced);
    } else {
        struct timeval tv = { .tv_sec = build_epoch, .tv_usec = 0 };
        settimeofday(&tv, NULL);
        s_manual_set = false;
        s_ntp_synced = false;
        s_last_sync_epoch = 0;
        ESP_LOGI(TAG, "Internal RTC cold-seeded from build time (%s %s)", __DATE__, __TIME__);
    }
}

void rtc_clock_get(struct tm *out) {
    if (!out) return;
    time_t now = time(NULL);
    localtime_r(&now, out);
}

void rtc_clock_set_hm(int hour, int minute) {
    struct tm tm_val;
    rtc_clock_get(&tm_val);
    tm_val.tm_hour = ((hour % 24) + 24) % 24;
    tm_val.tm_min = ((minute % 60) + 60) % 60;
    tm_val.tm_sec = 0;
    tm_val.tm_isdst = -1;
    time_t epoch = mktime(&tm_val);
    if (epoch >= 0) {
        struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
        settimeofday(&tv, NULL);
        s_manual_set = true;
        s_ntp_synced = false;
        rtc_clock_save();
    }
}

void rtc_clock_set_date(int year, int month, int day) {
    if (year < 2024) year = 2024;
    if (year > 2099) year = 2099;
    if (month < 1) month = 1;
    if (month > 12) month = 12;
    const int max_day = rtc_days_in_month(year, month);
    if (day < 1) day = 1;
    if (day > max_day) day = max_day;

    struct tm tm_val;
    rtc_clock_get(&tm_val);
    tm_val.tm_year = year - 1900;
    tm_val.tm_mon = month - 1;
    tm_val.tm_mday = day;
    tm_val.tm_isdst = -1;
    time_t epoch = mktime(&tm_val);
    if (epoch >= 0) {
        struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
        settimeofday(&tv, NULL);
        s_manual_set = true;
        s_ntp_synced = false;
        rtc_clock_save();
    }
}

void rtc_clock_set_epoch(int64_t unix_sec, bool from_ntp) {
    if (unix_sec < RTC_MIN_VALID_EPOCH) return;
    struct timeval tv = { .tv_sec = (time_t)unix_sec, .tv_usec = 0 };
    settimeofday(&tv, NULL);
    if (from_ntp) {
        s_ntp_synced = true;
        s_last_sync_epoch = unix_sec;
        s_manual_set = false;
    } else {
        s_manual_set = true;
        s_ntp_synced = false;
    }
    rtc_clock_save();
}

bool rtc_clock_is_manual(void) {
    return s_manual_set;
}

void rtc_clock_mark_manual(void) {
    s_manual_set = true;
}

bool rtc_clock_is_ntp_synced(void) {
    return s_ntp_synced;
}

int64_t rtc_clock_last_sync_epoch(void) {
    return s_last_sync_epoch;
}

void rtc_clock_tick_1s(void) {
    s_save_tick_cnt++;
    if (s_save_tick_cnt >= RTC_SAVE_PERIOD_SEC) {
        s_save_tick_cnt = 0;
        rtc_clock_save();
    }
}
