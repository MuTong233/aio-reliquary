#include "rtc_clock.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

static const char *TAG = "rtc_clock";

#define RTC_MIN_VALID_EPOCH 1700000000LL

static bool s_manual_set;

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

static void seed_from_build_time(void) {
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
        epoch = RTC_MIN_VALID_EPOCH;
    }
    struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
    settimeofday(&tv, NULL);
}

void rtc_clock_init(void) {
    time_t now = time(NULL);
    if ((long long)now < RTC_MIN_VALID_EPOCH) {
        seed_from_build_time();
        s_manual_set = false;
        ESP_LOGI(TAG, "Internal RTC cold-seeded from build time (%s %s)", __DATE__, __TIME__);
    } else {
        ESP_LOGI(TAG, "Internal RTC preserved across reset (epoch=%lld)", (long long)now);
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
        rtc_clock_mark_manual();
    }
}

bool rtc_clock_is_manual(void) {
    return s_manual_set;
}

void rtc_clock_mark_manual(void) {
    s_manual_set = true;
}
