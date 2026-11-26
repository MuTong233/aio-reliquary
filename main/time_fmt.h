#pragma once

#include <stdbool.h>
#include <stddef.h>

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
