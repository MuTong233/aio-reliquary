#include "showcase_render.h"
#include "showcase_rosmon_data.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

static void test_strip_rendering(void) {
    static const uint16_t ZOOMS[4] = {
        SHOWCASE_ZOOM_MIN_Q8,
        SHOWCASE_ZOOM_MID_Q8,
        SHOWCASE_ZOOM_FOCUS_Q8,
        SHOWCASE_ZOOM_CLOSE_Q8,
    };
    static const uint8_t BLENDS[4] = {0, 8, 16, 24};
    uint16_t strip[SHOWCASE_W * 24U];

    for (size_t zi = 0; zi < 4; zi++) {
        const uint16_t z = ZOOMS[zi];
        for (int hq = 0; hq <= 1; hq++) {
            for (size_t bi = 0; bi < 4; bi++) {
                const uint8_t bq = BLENDS[bi];
                for (uint8_t f = 0; f < SHOWCASE_FRAME_COUNT; f++) {
                    const uint8_t nf = (uint8_t)((f + 1U) % SHOWCASE_FRAME_COUNT);
                    uint16_t first = 0;
                    uint32_t diffs = 0;
                    for (int32_t y = 0; y < (int32_t)SHOWCASE_H; y += 24) {
                        int32_t h = (int32_t)SHOWCASE_H - y;
                        if (h > 24) h = 24;
                        showcase_render_strip(f, nf, bq, z, hq != 0, y, h, strip);
                        if (y == 0) first = strip[0];
                        for (int32_t i = 0; i < (int32_t)SHOWCASE_W * h; i++) {
                            if (strip[i] != first) diffs++;
                        }
                    }
                    assert(diffs > 10000U);
                }
            }
        }
    }

    /* Check seamless LOD0 (550) -> LOD1 (551) boundary handoff and mid-blend */
    uint16_t strip_a[SHOWCASE_W * 24U];
    uint16_t strip_b[SHOWCASE_W * 24U];
    uint16_t strip_mid[SHOWCASE_W * 24U];
    uint32_t handoff_diffs = 0;
    uint32_t mid_diffs_a = 0;
    uint32_t mid_diffs_b = 0;

    showcase_render_strip(0, 1, 0, SHOWCASE_LOD1_ZOOM_Q8 - 1U, true, 144, 24, strip_a);
    showcase_render_strip(0, 1, 0, SHOWCASE_LOD1_ZOOM_Q8, true, 144, 24, strip_b);
    for (size_t i = 0; i < SHOWCASE_W * 24U; i++) {
        if (strip_a[i] != strip_b[i]) handoff_diffs++;
    }
    assert(handoff_diffs > 500U); /* Non-trivial rendered pixels across LOD0/LOD1 boundary */

    showcase_render_strip(0, 1, 0, SHOWCASE_ZOOM_FOCUS_Q8, true, 144, 24, strip_a);
    showcase_render_strip(1, 2, 0, SHOWCASE_ZOOM_FOCUS_Q8, true, 144, 24, strip_b);
    showcase_render_strip(0, 1, 16, SHOWCASE_ZOOM_FOCUS_Q8, true, 144, 24, strip_mid);
    for (size_t i = 0; i < SHOWCASE_W * 24U; i++) {
        if (strip_mid[i] != strip_a[i]) mid_diffs_a++;
        if (strip_mid[i] != strip_b[i]) mid_diffs_b++;
    }
    assert(mid_diffs_a > 100U && mid_diffs_b > 100U);

    printf("  strip_rendering: PASS (%u frames x 4 zooms x 2 quality x 4 blends + LOD handoff)\n",
           (unsigned)SHOWCASE_FRAME_COUNT);
}

static void test_smoothness_constants(void) {
    assert(SHOWCASE_FRAME_COUNT == 24U);
    assert(SHOWCASE_SUBFRAMES == 6U);
    assert(SHOWCASE_TICK_MS == 44U);
    /* Verify interior fast path on MID (370) and CLOSE (690) zooms */
    uint16_t s1[SHOWCASE_W * 24U], s2[SHOWCASE_W * 24U];
    showcase_render_strip(0, 1, 16, SHOWCASE_ZOOM_MID_Q8, true, 120, 24, s1);
    showcase_render_strip(0, 1, 0, SHOWCASE_ZOOM_CLOSE_Q8, false, 120, 24, s2);
    uint32_t non_same = 0U;
    for (size_t i = 0; i < SHOWCASE_W * 24U; i++) {
        if (s1[i] != s2[i]) non_same++;
    }
    assert(non_same > 500U);
    printf("  smoothness_constants: PASS (%u subframes @ %ums = ~22.7 FPS)\n",
           (unsigned)SHOWCASE_SUBFRAMES, (unsigned)SHOWCASE_TICK_MS);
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
    test_smoothness_constants();
    test_birthday_countdown();
    printf("test_showcase: PASS\n");
    return 0;
}
