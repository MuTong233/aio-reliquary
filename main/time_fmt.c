#include "time_fmt.h"
#include <stdio.h>

void time_fmt_parts(int hour24, bool use_24h, int *out_hour, const char **out_ampm) {
    const int h24 = ((hour24 % 24) + 24) % 24;
    if (use_24h) {
        if (out_hour) *out_hour = h24;
        if (out_ampm) *out_ampm = "";
        return;
    }
    const char *ampm = (h24 >= 12) ? "PM" : "AM";
    int h12 = h24 % 12;
    if (h12 == 0) h12 = 12;
    if (out_hour) *out_hour = h12;
    if (out_ampm) *out_ampm = ampm;
}

void time_fmt_hm(int hour24, int min, bool use_24h, char *buf, size_t len) {
    if (!buf || len == 0U) return;
    int disp_h = 0;
    const char *ampm = "";
    const int m = ((min % 60) + 60) % 60;
    time_fmt_parts(hour24, use_24h, &disp_h, &ampm);
    if (use_24h) {
        snprintf(buf, len, "%02d:%02d", disp_h, m);
    } else {
        snprintf(buf, len, "%d:%02d %s", disp_h, m, ampm);
    }
}

void time_fmt_hms(int hour24, int min, int sec, bool use_24h, char *buf, size_t len) {
    if (!buf || len == 0U) return;
    int disp_h = 0;
    const char *ampm = "";
    const int m = ((min % 60) + 60) % 60;
    const int s = ((sec % 60) + 60) % 60;
    time_fmt_parts(hour24, use_24h, &disp_h, &ampm);
    if (use_24h) {
        snprintf(buf, len, "%02d:%02d:%02d", disp_h, m, s);
    } else {
        snprintf(buf, len, "%d:%02d:%02d %s", disp_h, m, s, ampm);
    }
}
