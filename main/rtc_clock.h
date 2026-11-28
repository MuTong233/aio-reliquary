#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

void rtc_clock_init(void);
void rtc_clock_apply_tz(void);
void rtc_clock_get(struct tm *out);
void rtc_clock_set_hm(int hour, int minute);
void rtc_clock_set_date(int year, int month, int day);
void rtc_clock_set_epoch(int64_t unix_sec, bool from_ntp);
int rtc_days_in_month(int year, int month);
bool rtc_clock_is_manual(void);
void rtc_clock_mark_manual(void);
bool rtc_clock_is_ntp_synced(void);
int64_t rtc_clock_last_sync_epoch(void);
void rtc_clock_save(void);
void rtc_clock_tick_1s(void);
