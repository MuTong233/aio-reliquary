#include "showcase_render.h"
#include "showcase_rosmon_data.h"
#include <stdbool.h>
#include <stddef.h>

#define SHOWCASE_LOD_SWITCH_Q8 460U

static inline int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static void render_scaled_strip(const showcase_frame_t *frm,
                                int32_t cx_q8, int32_t cy_q8, uint32_t step_q16,
                                int32_t y_start, int32_t y_count,
                                uint16_t *dst_rgb565) {
    const uint16_t *pal = frm->pal;
    const uint8_t *px = frm->pixels;
    const int32_t cx_q16 = cx_q8 << 8;
    const int32_t cy_q16 = cy_q8 << 8;
    const int32_t start_sx_q16 = cx_q16 - 120 * (int32_t)step_q16;

    for (int32_t row = 0; row < y_count; row++) {
        const int32_t y = y_start + row;
        if (y < 0 || y >= (int32_t)SHOWCASE_H) continue;

        const int32_t sy = clamp_i32((cy_q16 + (y - 160) * (int32_t)step_q16) >> 16,
                                     0, (int32_t)SHOWCASE_H - 1);
        const uint8_t *src_row = px + (size_t)sy * SHOWCASE_W;
        uint16_t *dst_row = dst_rgb565 + (size_t)row * SHOWCASE_W;

        int32_t sx_q16 = start_sx_q16;
        for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x++) {
            const int32_t sx = clamp_i32(sx_q16 >> 16, 0, (int32_t)SHOWCASE_W - 1);
            dst_row[x] = pal[src_row[sx]];
            sx_q16 += (int32_t)step_q16;
        }
    }
}

void showcase_render_strip(uint8_t frame_idx, uint16_t zoom_q8,
                           int32_t y_start, int32_t y_count,
                           uint16_t *dst_rgb565) {
    if (!dst_rgb565 || y_count <= 0) return;
    if (frame_idx >= SHOWCASE_FRAME_COUNT) {
        frame_idx = (uint8_t)(frame_idx % SHOWCASE_FRAME_COUNT);
    }
    if (zoom_q8 < SHOWCASE_ZOOM_MIN_Q8) zoom_q8 = SHOWCASE_ZOOM_MIN_Q8;
    if (zoom_q8 > SHOWCASE_ZOOM_CLOSE_Q8) zoom_q8 = SHOWCASE_ZOOM_CLOSE_Q8;

    if (zoom_q8 < SHOWCASE_LOD_SWITCH_Q8) {
        const showcase_frame_t *frm = &g_showcase_full[frame_idx];
        if (zoom_q8 == SHOWCASE_ZOOM_MIN_Q8) {
            const uint16_t *pal = frm->pal;
            const uint8_t *px = frm->pixels;
            for (int32_t row = 0; row < y_count; row++) {
                const int32_t y = y_start + row;
                if (y < 0 || y >= (int32_t)SHOWCASE_H) continue;
                const uint8_t *src_row = px + (size_t)y * SHOWCASE_W;
                uint16_t *dst_row = dst_rgb565 + (size_t)row * SHOWCASE_W;
                for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x++) {
                    dst_row[x] = pal[src_row[x]];
                }
            }
            return;
        }
        const int32_t t_q8 = ((int32_t)(zoom_q8 - SHOWCASE_ZOOM_MIN_Q8) * 256) /
                             (int32_t)(SHOWCASE_LOD1_ZOOM_Q8 - SHOWCASE_ZOOM_MIN_Q8);
        const int32_t cx_q8 = (120 << 8) + ((SHOWCASE_LOD0_ANCHOR_X - 120) * t_q8);
        const int32_t cy_q8 = (160 << 8) + ((SHOWCASE_LOD0_ANCHOR_Y - 160) * t_q8);
        const uint32_t step_q16 = (256U << 16) / (uint32_t)zoom_q8;
        render_scaled_strip(frm, cx_q8, cy_q8, step_q16, y_start, y_count, dst_rgb565);
        return;
    }

    const showcase_frame_t *frm = &g_showcase_focus[frame_idx];
    if (zoom_q8 == SHOWCASE_LOD1_ZOOM_Q8) {
        const uint16_t *pal = frm->pal;
        const uint8_t *px = frm->pixels;
        for (int32_t row = 0; row < y_count; row++) {
            const int32_t y = y_start + row;
            if (y < 0 || y >= (int32_t)SHOWCASE_H) continue;
            const uint8_t *src_row = px + (size_t)y * SHOWCASE_W;
            uint16_t *dst_row = dst_rgb565 + (size_t)row * SHOWCASE_W;
            for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x++) {
                dst_row[x] = pal[src_row[x]];
            }
        }
        return;
    }

    const uint32_t rel_q8 = ((uint32_t)zoom_q8 * 256U) / (uint32_t)SHOWCASE_LOD1_ZOOM_Q8;
    const uint32_t step_q16 = (256U << 16) / (rel_q8 > 0U ? rel_q8 : 1U);
    int32_t cx_q8 = 120 << 8;
    int32_t cy_q8 = 160 << 8;
    if (zoom_q8 > SHOWCASE_LOD1_ZOOM_Q8) {
        int32_t t_q8 = ((int32_t)(zoom_q8 - SHOWCASE_LOD1_ZOOM_Q8) * 256) /
                       (int32_t)(SHOWCASE_ZOOM_CLOSE_Q8 - SHOWCASE_LOD1_ZOOM_Q8);
        if (t_q8 > 256) t_q8 = 256;
        cx_q8 += (124 - 120) * t_q8;
        cy_q8 += (118 - 160) * t_q8;
    }
    render_scaled_strip(frm, cx_q8, cy_q8, step_q16, y_start, y_count, dst_rgb565);
}

static bool is_leap_year(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int days_in_month(int y, int m) {
    static const int d[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2 && is_leap_year(y)) return 29;
    return (m >= 1 && m <= 12) ? d[m - 1] : 30;
}

static int day_of_year(int y, int m, int d) {
    int sum = d;
    for (int i = 1; i < m; i++) {
        sum += days_in_month(y, i);
    }
    return sum;
}

int showcase_days_until_birthday(int year, int month_1_12, int day_1_31) {
    if (month_1_12 == 7 && day_1_31 == 6) return 0;
    const int cur_doy = day_of_year(year, month_1_12, day_1_31);
    const int bday_this = day_of_year(year, 7, 6);
    if (cur_doy < bday_this) {
        return bday_this - cur_doy;
    }
    const int days_this_year = is_leap_year(year) ? 366 : 365;
    const int bday_next = day_of_year(year + 1, 7, 6);
    return (days_this_year - cur_doy) + bday_next;
}
