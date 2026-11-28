#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * Convert a 24-hour value (normalized modulo 24) to display hour and AM/PM tag.
 * In 24h mode, out_hour = hour24 (0..23) and out_ampm = "".
 * In 12h mode, out_hour = 1..12 and out_ampm = "AM" or "PM".
 */
void time_fmt_parts(int hour24, bool use_24h, int *out_hour, const char **out_ampm);

/**
 * Format hour and minute into buf as "HH:MM" (24h) or "h:MM AM/PM" (12h).
 */
void time_fmt_hm(int hour24, int min, bool use_24h, char *buf, size_t len);

/**
 * Format hour, minute, and second into buf as "HH:MM:SS" (24h) or "h:MM:SS AM/PM" (12h).
 */
void time_fmt_hms(int hour24, int min, int sec, bool use_24h, char *buf, size_t len);

/** Clamp whole-hour UTC timezone offset to [-12, +14]. */
int8_t time_fmt_clamp_tz(int tz_offset_h);

/** Effective UTC offset in hours including optional +1h Daylight Saving Time. */
int time_fmt_effective_utc_offset(int8_t tz_offset_h, bool dst_enabled);

/**
 * Format POSIX TZ string (note POSIX inverted sign: UTC+8 -> "UTC-8", UTC-5 -> "UTC+5", 0 -> "UTC0").
 */
void time_fmt_posix_tz(int8_t tz_offset_h, bool dst_enabled, char *buf, size_t len);

/**
 * Format human-readable UTC label: e.g. "UTC+8", "UTC-5", "UTC+0", or "UTC+8 +1h" when DST enabled.
 */
void time_fmt_utc_label(int8_t tz_offset_h, bool dst_enabled, char *buf, size_t len);
