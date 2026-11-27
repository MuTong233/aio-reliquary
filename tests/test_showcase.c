#include "showcase_render.h"
#include "showcase_rosmon_data.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void test_strip_rendering(void) {
    static const uint16_t ZOOMS[4] = {
        SHOWCASE_ZOOM_MIN_Q8,
        SHOWCASE_ZOOM_MID_Q8,
        SHOWCASE_ZOOM_FOCUS_Q8,
        SHOWCASE_ZOOM_CLOSE_Q8,
    };
    uint16_t strip[SHOWCASE_W * 16U];

    for (size_t zi = 0; zi < 4; zi++) {
        const uint16_t z = ZOOMS[zi];
        for (uint8_t f = 0; f < SHOWCASE_FRAME_COUNT; f++) {
            uint16_t first = 0;
            uint32_t diffs = 0;
            for (int32_t y = 0; y < (int32_t)SHOWCASE_H; y += 16) {
                showcase_render_strip(f, z, y, 16, strip);
                if (y == 0) first = strip[0];
                for (size_t i = 0; i < SHOWCASE_W * 16U; i++) {
                    if (strip[i] != first) diffs++;
                }
            }
            assert(diffs > 10000U);
        }
    }
    printf("  strip_rendering: PASS (20 frames x 4 zoom levels x 20 strips)\n");
}

static void test_birthday_countdown(void) {
    assert(showcase_days_until_birthday(2026, 7, 6) == 0);
    assert(showcase_days_until_birthday(2026, 7, 5) == 1);
    assert(showcase_days_until_birthday(2026, 7, 7) == 364); /* 2026->2027 non-leap */
    assert(showcase_days_until_birthday(2027, 7, 7) == 365); /* 2028 leap Feb 29 included */
    assert(showcase_days_until_birthday(2026, 11, 27) == 221);
    printf("  birthday_countdown: PASS (leap-year and exact day checks)\n");
}

int main(void) {
    printf("test_showcase:\n");
    test_strip_rendering();
    test_birthday_countdown();
    printf("test_showcase: PASS\n");
    return 0;
}
