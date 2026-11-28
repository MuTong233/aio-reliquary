#include "showcase_render.h"
#include "showcase_rosmon_data.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define SHOWCASE_LOD_SWITCH_Q8 SHOWCASE_LOD1_ZOOM_Q8

static inline int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline uint16_t lerp565_q5(uint16_t a, uint16_t b, uint32_t w) {
    const uint32_t pa = ((uint32_t)a | ((uint32_t)a << 16)) & 0x07E0F81FU;
    const uint32_t pb = ((uint32_t)b | ((uint32_t)b << 16)) & 0x07E0F81FU;
    const uint32_t p = ((pa * (32U - w) + pb * w) >> 5) & 0x07E0F81FU;
    return (uint16_t)(p | (p >> 16));
}

static inline uint16_t sample_bilinear_row(const uint8_t *row0, const uint8_t *row1,
                                           const uint16_t *pal_ram,
                                           int32_t sx0, int32_t sx1,
                                           uint32_t wx, uint32_t wy) {
    const uint8_t i00 = row0[sx0];
    const uint8_t i10 = row0[sx1];
    const uint8_t i01 = row1[sx0];
    const uint8_t i11 = row1[sx1];
    if (i00 == i10 && i00 == i01 && i00 == i11) {
        return pal_ram[i00];
    }
    const uint16_t top = (i00 == i10 || wx == 0U)
                             ? pal_ram[i00]
                             : lerp565_q5(pal_ram[i00], pal_ram[i10], wx);
    if (wy == 0U || (row0 == row1 && i01 == i00 && i11 == i10)) {
        return top;
    }
    const uint16_t bot = (i01 == i11 || wx == 0U)
                             ? pal_ram[i01]
                             : lerp565_q5(pal_ram[i01], pal_ram[i11], wx);
    return (top == bot) ? top : lerp565_q5(top, bot, wy);
}

static void render_native_strip(const showcase_frame_t *frm_a,
                                const showcase_frame_t *frm_b,
                                const uint16_t *pal_ram,
                                uint8_t blend_q5,
                                int32_t y_start, int32_t y_count,
                                uint16_t *dst_rgb565) {
    const uint8_t *px_a = frm_a->pixels;
    const uint8_t *px_b = frm_b->pixels;

    for (int32_t row = 0; row < y_count; row++) {
        const int32_t y = y_start + row;
        if (y < 0 || y >= (int32_t)SHOWCASE_H) continue;

        const size_t row_off = (size_t)y * SHOWCASE_W;
        const uint8_t *src_a = px_a + row_off;
        uint16_t *dst_row = dst_rgb565 + (size_t)row * SHOWCASE_W;

        if (blend_q5 == 0U) {
            for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x += 4) {
                dst_row[x + 0] = pal_ram[src_a[x + 0]];
                dst_row[x + 1] = pal_ram[src_a[x + 1]];
                dst_row[x + 2] = pal_ram[src_a[x + 2]];
                dst_row[x + 3] = pal_ram[src_a[x + 3]];
            }
        } else {
            const uint8_t *src_b = px_b + row_off;
            for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x++) {
                const uint8_t ia = src_a[x];
                const uint8_t ib = src_b[x];
                dst_row[x] = (ia == ib)
                                 ? pal_ram[ia]
                                 : lerp565_q5(pal_ram[ia], pal_ram[ib], blend_q5);
            }
        }
    }
}

static void render_scaled_strip_fast(const showcase_frame_t *frm_a,
                                     const uint16_t *pal_ram,
                                     int32_t cx_q8, int32_t cy_q8, uint32_t step_q16,
                                     int32_t y_start, int32_t y_count,
                                     uint16_t *dst_rgb565) {
    const uint8_t *px_a = frm_a->pixels;
    const int32_t cx_q16 = cx_q8 << 8;
    const int32_t cy_q16 = cy_q8 << 8;
    const int32_t start_sx_q16 = cx_q16 - 120 * (int32_t)step_q16;
    const int32_t end_sx_q16 = start_sx_q16 + ((int32_t)SHOWCASE_W - 1) * (int32_t)step_q16;
    const bool interior_x = (start_sx_q16 >= 0) &&
                            (end_sx_q16 < ((int32_t)SHOWCASE_W << 16));

    for (int32_t row = 0; row < y_count; row++) {
        const int32_t y = y_start + row;
        if (y < 0 || y >= (int32_t)SHOWCASE_H) continue;

        const int32_t sy = clamp_i32((cy_q16 + (y - 160) * (int32_t)step_q16) >> 16,
                                     0, (int32_t)SHOWCASE_H - 1);
        const uint8_t *src_row = px_a + (size_t)sy * SHOWCASE_W;
        uint16_t *dst_row = dst_rgb565 + (size_t)row * SHOWCASE_W;

        int32_t sx_q16 = start_sx_q16;
        if (interior_x) {
            for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x++) {
                dst_row[x] = pal_ram[src_row[sx_q16 >> 16]];
                sx_q16 += (int32_t)step_q16;
            }
        } else {
            for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x++) {
                const int32_t sx = clamp_i32(sx_q16 >> 16, 0, (int32_t)SHOWCASE_W - 1);
                dst_row[x] = pal_ram[src_row[sx]];
                sx_q16 += (int32_t)step_q16;
            }
        }
    }
}

static void render_scaled_strip_bilinear(const showcase_frame_t *frm_a,
                                         const showcase_frame_t *frm_b,
                                         const uint16_t *pal_ram,
                                         uint8_t blend_q5,
                                         int32_t cx_q8, int32_t cy_q8, uint32_t step_q16,
                                         int32_t y_start, int32_t y_count,
                                         uint16_t *dst_rgb565) {
    const uint8_t *px_a = frm_a->pixels;
    const uint8_t *px_b = frm_b->pixels;
    const int32_t cx_q16 = cx_q8 << 8;
    const int32_t cy_q16 = cy_q8 << 8;
    const int32_t start_sx_q16 = cx_q16 - 120 * (int32_t)step_q16;
    const int32_t end_sx_q16 = start_sx_q16 + ((int32_t)SHOWCASE_W - 1) * (int32_t)step_q16;
    const bool interior_x = (start_sx_q16 >= 0) &&
                            (end_sx_q16 < (((int32_t)SHOWCASE_W - 1) << 16));

    for (int32_t row = 0; row < y_count; row++) {
        const int32_t y = y_start + row;
        if (y < 0 || y >= (int32_t)SHOWCASE_H) continue;

        const int32_t sy_q16 = cy_q16 + (y - 160) * (int32_t)step_q16;
        const int32_t sy0 = clamp_i32(sy_q16 >> 16, 0, (int32_t)SHOWCASE_H - 1);
        const int32_t sy1 = clamp_i32(sy0 + 1, 0, (int32_t)SHOWCASE_H - 1);
        const uint32_t wy = (sy_q16 >= 0 && sy0 < (int32_t)SHOWCASE_H - 1)
                                ? ((uint32_t)(sy_q16 >> 11) & 31U)
                                : 0U;

        const size_t off0 = (size_t)sy0 * SHOWCASE_W;
        const size_t off1 = (size_t)sy1 * SHOWCASE_W;
        const uint8_t *a_row0 = px_a + off0;
        const uint8_t *a_row1 = px_a + off1;
        uint16_t *dst_row = dst_rgb565 + (size_t)row * SHOWCASE_W;

        int32_t sx_q16 = start_sx_q16;
        if (blend_q5 == 0U) {
            if (interior_x) {
                for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x++) {
                    const int32_t sx0 = sx_q16 >> 16;
                    const uint32_t wx = (uint32_t)(sx_q16 >> 11) & 31U;
                    dst_row[x] = sample_bilinear_row(a_row0, a_row1, pal_ram, sx0, sx0 + 1, wx, wy);
                    sx_q16 += (int32_t)step_q16;
                }
            } else {
                for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x++) {
                    const int32_t sx0 = clamp_i32(sx_q16 >> 16, 0, (int32_t)SHOWCASE_W - 1);
                    const int32_t sx1 = clamp_i32(sx0 + 1, 0, (int32_t)SHOWCASE_W - 1);
                    const uint32_t wx = (sx_q16 >= 0 && sx0 < (int32_t)SHOWCASE_W - 1)
                                            ? ((uint32_t)(sx_q16 >> 11) & 31U)
                                            : 0U;
                    dst_row[x] = sample_bilinear_row(a_row0, a_row1, pal_ram, sx0, sx1, wx, wy);
                    sx_q16 += (int32_t)step_q16;
                }
            }
        } else {
            const uint8_t *b_row0 = px_b + off0;
            const uint8_t *b_row1 = px_b + off1;
            if (interior_x) {
                for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x++) {
                    const int32_t sx0 = sx_q16 >> 16;
                    const int32_t sx1 = sx0 + 1;
                    const uint32_t wx = (uint32_t)(sx_q16 >> 11) & 31U;
                    const uint16_t ca = sample_bilinear_row(a_row0, a_row1, pal_ram, sx0, sx1, wx, wy);
                    if (a_row0[sx0] == b_row0[sx0] && a_row0[sx1] == b_row0[sx1] &&
                        a_row1[sx0] == b_row1[sx0] && a_row1[sx1] == b_row1[sx1]) {
                        dst_row[x] = ca;
                    } else {
                        const uint16_t cb = sample_bilinear_row(b_row0, b_row1, pal_ram, sx0, sx1, wx, wy);
                        dst_row[x] = (ca == cb) ? ca : lerp565_q5(ca, cb, blend_q5);
                    }
                    sx_q16 += (int32_t)step_q16;
                }
            } else {
                for (int32_t x = 0; x < (int32_t)SHOWCASE_W; x++) {
                    const int32_t sx0 = clamp_i32(sx_q16 >> 16, 0, (int32_t)SHOWCASE_W - 1);
                    const int32_t sx1 = clamp_i32(sx0 + 1, 0, (int32_t)SHOWCASE_W - 1);
                    const uint32_t wx = (sx_q16 >= 0 && sx0 < (int32_t)SHOWCASE_W - 1)
                                            ? ((uint32_t)(sx_q16 >> 11) & 31U)
                                            : 0U;
                    const uint16_t ca = sample_bilinear_row(a_row0, a_row1, pal_ram, sx0, sx1, wx, wy);
                    if (a_row0[sx0] == b_row0[sx0] && a_row0[sx1] == b_row0[sx1] &&
                        a_row1[sx0] == b_row1[sx0] && a_row1[sx1] == b_row1[sx1]) {
                        dst_row[x] = ca;
                    } else {
                        const uint16_t cb = sample_bilinear_row(b_row0, b_row1, pal_ram, sx0, sx1, wx, wy);
                        dst_row[x] = (ca == cb) ? ca : lerp565_q5(ca, cb, blend_q5);
                    }
                    sx_q16 += (int32_t)step_q16;
                }
            }
        }
    }
}

void showcase_render_strip(uint8_t frame_idx, uint8_t next_frame_idx, uint8_t blend_q5,
                           uint16_t zoom_q8, bool high_quality,
                           int32_t y_start, int32_t y_count,
                           uint16_t *dst_rgb565) {
    if (!dst_rgb565 || y_count <= 0) return;

    frame_idx = (uint8_t)(frame_idx % SHOWCASE_FRAME_COUNT);
    next_frame_idx = (uint8_t)(next_frame_idx % SHOWCASE_FRAME_COUNT);
    if (blend_q5 > 31U) blend_q5 = 31U;
    if (next_frame_idx == frame_idx) blend_q5 = 0U;

    if (zoom_q8 < SHOWCASE_ZOOM_MIN_Q8) zoom_q8 = SHOWCASE_ZOOM_MIN_Q8;
    if (zoom_q8 > SHOWCASE_ZOOM_CLOSE_Q8) zoom_q8 = SHOWCASE_ZOOM_CLOSE_Q8;

    const bool use_lod0 = (zoom_q8 < SHOWCASE_LOD_SWITCH_Q8);
    const showcase_frame_t *table = use_lod0 ? g_showcase_full : g_showcase_focus;
    const showcase_frame_t *frm_a = &table[frame_idx];
    const showcase_frame_t *frm_b = &table[next_frame_idx];

    uint16_t pal_ram[256];
    memcpy(pal_ram, frm_a->pal, sizeof(pal_ram));

    if (use_lod0) {
        if (zoom_q8 == SHOWCASE_ZOOM_MIN_Q8) {
            render_native_strip(frm_a, frm_b, pal_ram, blend_q5, y_start, y_count, dst_rgb565);
            return;
        }
        const int32_t t_q8 = ((int32_t)(zoom_q8 - SHOWCASE_ZOOM_MIN_Q8) * 256) /
                             (int32_t)(SHOWCASE_LOD1_ZOOM_Q8 - SHOWCASE_ZOOM_MIN_Q8);
        const int32_t cx_q8 = (120 << 8) + ((SHOWCASE_LOD0_ANCHOR_X - 120) * t_q8);
        const int32_t cy_q8 = (160 << 8) + ((SHOWCASE_LOD0_ANCHOR_Y - 160) * t_q8);
        const uint32_t step_q16 = (256U << 16) / (uint32_t)zoom_q8;
        if (high_quality) {
            render_scaled_strip_bilinear(frm_a, frm_b, pal_ram, blend_q5,
                                         cx_q8, cy_q8, step_q16, y_start, y_count, dst_rgb565);
        } else {
            render_scaled_strip_fast(frm_a, pal_ram,
                                     cx_q8, cy_q8, step_q16, y_start, y_count, dst_rgb565);
        }
        return;
    }

    if (zoom_q8 == SHOWCASE_LOD1_ZOOM_Q8) {
        render_native_strip(frm_a, frm_b, pal_ram, blend_q5, y_start, y_count, dst_rgb565);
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
    if (high_quality) {
        render_scaled_strip_bilinear(frm_a, frm_b, pal_ram, blend_q5,
                                     cx_q8, cy_q8, step_q16, y_start, y_count, dst_rgb565);
    } else {
        render_scaled_strip_fast(frm_a, pal_ram,
                                 cx_q8, cy_q8, step_q16, y_start, y_count, dst_rgb565);
    }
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
