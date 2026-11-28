#include "time_fmt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    struct {
        int h24;
        int min;
        int sec;
        int exp_h12;
        const char *exp_ampm;
        const char *exp_hm24;
        const char *exp_hm12;
        const char *exp_hms24;
        const char *exp_hms12;
    } cases[] = {
        {  0,  0,  0, 12, "AM", "00:00", "12:00 AM", "00:00:00", "12:00:00 AM" },
        {  0,  5,  9, 12, "AM", "00:05", "12:05 AM", "00:05:09", "12:05:09 AM" },
        {  9, 30,  0,  9, "AM", "09:30", "9:30 AM",  "09:30:00", "9:30:00 AM"  },
        { 11, 59, 59, 11, "AM", "11:59", "11:59 AM", "11:59:59", "11:59:59 AM" },
        { 12,  0,  0, 12, "PM", "12:00", "12:00 PM", "12:00:00", "12:00:00 PM" },
        { 12, 45,  0, 12, "PM", "12:45", "12:45 PM", "12:45:00", "12:45:00 PM" },
        { 13,  5,  2,  1, "PM", "13:05", "1:05 PM",  "13:05:02", "1:05:02 PM"  },
        { 23, 59, 59, 11, "PM", "23:59", "11:59 PM", "23:59:59", "11:59:59 PM" },
    };

    char buf[32];
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        int h = -1;
        const char *ampm = NULL;

        time_fmt_parts(cases[i].h24, true, &h, &ampm);
        assert(h == cases[i].h24);
        assert(strcmp(ampm, "") == 0);

        time_fmt_parts(cases[i].h24, false, &h, &ampm);
        assert(h == cases[i].exp_h12);
        assert(strcmp(ampm, cases[i].exp_ampm) == 0);

        time_fmt_hm(cases[i].h24, cases[i].min, true, buf, sizeof(buf));
        assert(strcmp(buf, cases[i].exp_hm24) == 0);

        time_fmt_hm(cases[i].h24, cases[i].min, false, buf, sizeof(buf));
        assert(strcmp(buf, cases[i].exp_hm12) == 0);

        time_fmt_hms(cases[i].h24, cases[i].min, cases[i].sec, true, buf, sizeof(buf));
        assert(strcmp(buf, cases[i].exp_hms24) == 0);

        time_fmt_hms(cases[i].h24, cases[i].min, cases[i].sec, false, buf, sizeof(buf));
        assert(strcmp(buf, cases[i].exp_hms12) == 0);
    }

    int norm_h = -1;
    const char *norm_ampm = NULL;
    time_fmt_parts(-1, false, &norm_h, &norm_ampm);
    assert(norm_h == 11 && strcmp(norm_ampm, "PM") == 0);
    time_fmt_parts(24, true, &norm_h, &norm_ampm);
    assert(norm_h == 0 && strcmp(norm_ampm, "") == 0);

    assert(time_fmt_clamp_tz(-99) == -12 && time_fmt_clamp_tz(99) == 14);
    assert(time_fmt_effective_utc_offset(8, false) == 8);
    assert(time_fmt_effective_utc_offset(8, true) == 9);
    time_fmt_posix_tz(8, false, buf, sizeof(buf));
    assert(strcmp(buf, "UTC-8") == 0);
    time_fmt_posix_tz(-5, false, buf, sizeof(buf));
    assert(strcmp(buf, "UTC+5") == 0);
    time_fmt_posix_tz(0, false, buf, sizeof(buf));
    assert(strcmp(buf, "UTC0") == 0);
    time_fmt_posix_tz(8, true, buf, sizeof(buf));
    assert(strcmp(buf, "UTC-9") == 0);
    time_fmt_utc_label(8, false, buf, sizeof(buf));
    assert(strcmp(buf, "UTC+8") == 0);
    time_fmt_utc_label(-5, true, buf, sizeof(buf));
    assert(strcmp(buf, "UTC-5 +1h") == 0);

    printf("test_time_fmt: PASS (8 boundary cases + wrap + POSIX TZ/DST)\n");
    return 0;
}
