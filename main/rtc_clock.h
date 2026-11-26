#pragma once

#include <stdbool.h>
#include <time.h>

void rtc_clock_init(void);
void rtc_clock_get(struct tm *out);
void rtc_clock_set_hm(int hour, int minute);
void rtc_clock_set_date(int year, int month, int day);
int rtc_days_in_month(int year, int month);
bool rtc_clock_is_manual(void);
void rtc_clock_mark_manual(void);
void rtc_clock_save(void);
void rtc_clock_tick_1s(void);
