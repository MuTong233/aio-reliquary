#include "ui_app.h"
#include "ui_theme.h"
#include "lvgl_private.h"
#include "esp_log.h"
#include "i18n.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "app_gallery";

#define GAL_W          120
#define GAL_H          160
#define FIRE_W         60
#define FIRE_H         80
#define ART_COUNT      8
#define ART_FIRE_IDX   5
#define STAR_COUNT     48
#define MATRIX_COLS    20
#define FS_HUD_TICKS   30U

typedef struct {
    int32_t x;
    int32_t y;
    int32_t z;
} star_t;

typedef struct {
    int16_t head;
    uint8_t speed;
    uint8_t len;
} matrix_col_t;

typedef struct {
    uint16_t aurora_lut[256];
    uint16_t meta_lut[256];
    uint16_t fire_lut[256];
    star_t stars[STAR_COUNT];
    matrix_col_t cols[MATRIX_COLS];
    uint32_t rng;
    uint16_t *strip_pixels;
    size_t strip_bytes;
    uint8_t *fire;
    lv_draw_buf_t strip_buf;
} gallery_ctx_t;

static const int8_t SIN64[64] = {
       0,   12,   25,   37,   49,   60,   71,   81,
      90,   98,  106,  112,  117,  122,  125,  126,
     127,  126,  125,  122,  117,  112,  106,   98,
      90,   81,   71,   60,   49,   37,   25,   12,
       0,  -12,  -25,  -37,  -49,  -60,  -71,  -81,
     -90,  -98, -106, -112, -117, -122, -125, -126,
    -127, -126, -125, -122, -117, -112, -106,  -98,
     -90,  -81,  -71,  -60,  -49,  -37,  -25,  -12,
};

static const str_id_t ART_NAMES[ART_COUNT] = {
    STR_GAL_AURORA,
    STR_GAL_METABALLS,
    STR_GAL_SUNSET,
    STR_GAL_STARFIELD,
    STR_GAL_MATRIX,
    STR_GAL_FIRE,
    STR_GAL_MANDELBROT,
    STR_GAL_COLORBARS,
};

static const bool ART_DYNAMIC[ART_COUNT] = {
    true, true, true, true, true, true, false, false
};

static const uint32_t s_gal_magic_win = 0x47414C31U;
static const uint32_t s_gal_magic_fs  = 0x47414C32U;

static const lv_image_dsc_t s_gal_src_win = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_RAW,
        .flags = 0,
        .w = GAL_W,
        .h = GAL_H,
        .stride = GAL_W * 2U,
    },
    .data_size = sizeof(s_gal_magic_win),
    .data = (const uint8_t *)&s_gal_magic_win,
};

static const lv_image_dsc_t s_gal_src_fs = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_RAW,
        .flags = 0,
        .w = UI_SCREEN_W,
        .h = UI_SCREEN_H,
        .stride = UI_SCREEN_W * 2U,
    },
    .data_size = sizeof(s_gal_magic_fs),
    .data = (const uint8_t *)&s_gal_magic_fs,
};

static bool s_decoder_registered = false;
static gallery_ctx_t *s_ctx = NULL;

static int s_art_idx = 0;
static bool s_animate = true;
static bool s_fullscreen = false;
static uint32_t s_frame = 0;
static uint32_t s_slide_ticks = 0;
static uint32_t s_fs_hud_ticks = 0;

static lv_obj_t *s_frame_card = NULL;
static lv_obj_t *s_canvas = NULL;
static lv_obj_t *s_title_lbl = NULL;
static lv_obj_t *s_meta_lbl = NULL;
static lv_obj_t *s_fs_pill = NULL;
static lv_obj_t *s_fs_lbl = NULL;
static lv_timer_t *s_timer = NULL;

static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((uint16_t)(r >> 3) << 11) |
                      ((uint16_t)(g >> 2) << 5) |
                      ((uint16_t)(b >> 3)));
}

static inline int32_t isin(int32_t idx) {
    return SIN64[(uint32_t)idx & 63U];
}

static inline uint32_t fast_rand(gallery_ctx_t *ctx) {
    ctx->rng = ctx->rng * 1664525U + 1013904223U;
    return ctx->rng;
}

static void init_luts(gallery_ctx_t *ctx) {
    for (int i = 0; i < 256; i++) {
        /* Aurora LUT */
        const uint8_t ar = (uint8_t)((i > 140) ? (i - 140) : 10);
        const uint8_t ag = (uint8_t)((i * 3) >> 2);
        const uint8_t ab = (uint8_t)(75 + (i >> 1));
        ctx->aurora_lut[i] = rgb565(ar, ag, ab);

        /* Metaballs neon teal -> violet -> gold LUT */
        uint8_t mr = 8, mg = 10, mb = 24;
        if (i >= 48 && i < 128) {
            const int t = i - 48;
            mr = (uint8_t)(16 + (t * 78) / 80);
            mg = (uint8_t)(20 + (t * 200) / 80);
            mb = (uint8_t)(48 + (t * 164) / 80);
        } else if (i >= 128 && i < 200) {
            const int t = i - 128;
            mr = (uint8_t)(94 + (t * 150) / 72);
            mg = (uint8_t)(220 - (t * 40) / 72);
            mb = (uint8_t)(212 - (t * 120) / 72);
        } else if (i >= 200) {
            const int t = i - 200;
            mr = 255;
            mg = (uint8_t)(180 + (t * 75) / 56);
            mb = (uint8_t)(100 + (t * 155) / 56);
        }
        ctx->meta_lut[i] = rgb565(mr, mg, mb);

        /* Fire black -> red -> orange -> white LUT */
        uint8_t fr = 0, fg = 0, fb = 0;
        if (i < 85) {
            fr = (uint8_t)(i * 3);
        } else if (i < 170) {
            fr = 255;
            fg = (uint8_t)((i - 85) * 3);
        } else {
            fr = 255;
            fg = 255;
            fb = (uint8_t)((i - 170) * 3);
        }
        ctx->fire_lut[i] = rgb565(fr, fg, fb);
    }
}

static void init_stars(gallery_ctx_t *ctx) {
    uint32_t rng = 0x13579BDFU;
    for (int i = 0; i < STAR_COUNT; i++) {
        rng = rng * 1664525U + 1013904223U;
        ctx->stars[i].x = (int32_t)((rng >> 16) % 200U) - 100;
        rng = rng * 1664525U + 1013904223U;
        ctx->stars[i].y = (int32_t)((rng >> 16) % 240U) - 120;
        ctx->stars[i].z = 8 + (i * 2);
    }
}

static void init_matrix(gallery_ctx_t *ctx) {
    for (int c = 0; c < MATRIX_COLS; c++) {
        const uint32_t r = fast_rand(ctx);
        ctx->cols[c].head = (int16_t)(-((int)(r & 31U)));
        ctx->cols[c].speed = (uint8_t)(1U + ((r >> 8) & 1U));
        ctx->cols[c].len = (uint8_t)(10U + ((r >> 12) % 18U));
    }
}

static void step_starfield(gallery_ctx_t *ctx) {
    for (int i = 0; i < STAR_COUNT; i++) {
        ctx->stars[i].z -= 3;
        if (ctx->stars[i].z <= 2) {
            ctx->stars[i].z = 104;
        }
    }
}

static void step_matrix(gallery_ctx_t *ctx) {
    const int rows = GAL_H / 5;
    for (int c = 0; c < MATRIX_COLS; c++) {
        ctx->cols[c].head += (int16_t)ctx->cols[c].speed;
        if (ctx->cols[c].head - (int16_t)ctx->cols[c].len > rows) {
            const uint32_t r = fast_rand(ctx);
            ctx->cols[c].head = (int16_t)(-((int)(r & 7U)));
            ctx->cols[c].speed = (uint8_t)(1U + ((r >> 8) & 1U));
            ctx->cols[c].len = (uint8_t)(10U + ((r >> 12) % 18U));
        }
    }
}

static void step_fire(gallery_ctx_t *ctx) {
    uint8_t *fire = ctx->fire;
    if (!fire) return;

    for (int x = 0; x < FIRE_W; x++) {
        const uint32_t r = fast_rand(ctx);
        fire[(FIRE_H - 1) * FIRE_W + x] = ((r & 7U) == 0U) ? 140U : (uint8_t)(210U + (r & 45U));
    }

    for (int y = 0; y < FIRE_H - 1; y++) {
        for (int x = 0; x < FIRE_W; x++) {
            const int xl = (x > 0) ? (x - 1) : 0;
            const int xr = (x + 1 < FIRE_W) ? (x + 1) : (FIRE_W - 1);
            const uint32_t below = fire[(y + 1) * FIRE_W + xl] +
                                   fire[(y + 1) * FIRE_W + x] +
                                   fire[(y + 1) * FIRE_W + xr] +
                                   fire[((y + 2 < FIRE_H) ? (y + 2) : (FIRE_H - 1)) * FIRE_W + x];
            int val = (int)(below >> 2) - (int)(fast_rand(ctx) & 3U);
            if (val < 0) val = 0;
            fire[y * FIRE_W + x] = (uint8_t)val;
        }
    }
}

static void sync_art_resources(void) {
    if (!s_ctx) return;
    if (s_art_idx == ART_FIRE_IDX) {
        if (!s_ctx->fire) {
            s_ctx->fire = calloc(1, FIRE_W * FIRE_H);
            if (s_ctx->fire) {
                for (int i = 0; i < 6; i++) step_fire(s_ctx);
            }
        }
    } else if (s_ctx->fire) {
        free(s_ctx->fire);
        s_ctx->fire = NULL;
    }
}

static void render_aurora_row(const gallery_ctx_t *ctx, int y, uint32_t frame, uint16_t *row) {
    const int32_t t1 = (int32_t)(frame & 63U);
    const int32_t t2 = (int32_t)((frame * 2U) & 63U);
    const int32_t sy = isin((y >> 1) - t1);
    for (int x = 0; x < GAL_W; x++) {
        const int32_t v1 = isin((x >> 1) + t1);
        const int32_t v2 = isin(((x + y) >> 2) + t2);
        int32_t wave = (v1 + sy + v2) / 3 + 128;
        if (wave < 0) wave = 0;
        if (wave > 255) wave = 255;
        row[x] = ctx->aurora_lut[wave];
    }
}

static void render_metaballs_row(const gallery_ctx_t *ctx, int y, uint32_t frame, uint16_t *row) {
    const int32_t t1 = (int32_t)(frame & 63U);
    const int32_t t2 = (int32_t)((frame * 2U) & 63U);
    const int32_t bx[3] = {
        (GAL_W / 2) + (isin(t1) * 34) / 127,
        (GAL_W / 2) + (isin(t2 + 16) * 30) / 127,
        (GAL_W / 2) + (isin(64 - t1 + 8) * 26) / 127,
    };
    const int32_t by[3] = {
        (GAL_H / 2) + (isin(t1 + 16) * 44) / 127,
        (GAL_H / 2) + (isin(t1 + 32) * 38) / 127,
        (GAL_H / 2) + (isin(t2 + 24) * 32) / 127,
    };
    const int32_t dy0 = y - by[0];
    const int32_t dy1 = y - by[1];
    const int32_t dy2 = y - by[2];
    const int32_t dy02 = dy0 * dy0;
    const int32_t dy12 = dy1 * dy1;
    const int32_t dy22 = dy2 * dy2;
    for (int x = 0; x < GAL_W; x++) {
        const int32_t dx0 = x - bx[0];
        const int32_t dx1 = x - bx[1];
        const int32_t dx2 = x - bx[2];
        int32_t sum = 14000 / (dx0 * dx0 + dy02 + 24) +
                      11500 / (dx1 * dx1 + dy12 + 24) +
                       9500 / (dx2 * dx2 + dy22 + 24);
        if (sum > 255) sum = 255;
        row[x] = ctx->meta_lut[sum];
    }
}

static void render_sunset_row(int y, uint32_t frame, uint16_t *row) {
    const int horizon = 90;
    const int sun_cx = GAL_W / 2;
    const int sun_cy = 58;
    const int sun_r2 = 28 * 28;
    const int scroll = (int)(frame & 7U);

    if (y < horizon) {
        const int dy = y - sun_cy;
        const int dy2 = dy * dy;
        const bool sun_band = (y < 52) || ((y & 3) != 0);
        const uint8_t sun_g = (uint8_t)(240 - (y * 2));
        const uint16_t sky_col = rgb565((uint8_t)(20 + y), (uint8_t)(10 + (y >> 2)), (uint8_t)(58 + y));
        const uint16_t sun_col = rgb565(255, sun_g, 56);
        for (int x = 0; x < GAL_W; x++) {
            const int dx = x - sun_cx;
            row[x] = (sun_band && (dx * dx + dy2 <= sun_r2)) ? sun_col : sky_col;
        }
    } else {
        const int dy = y - horizon + 4;
        const int gy = (180 / dy) + scroll;
        const bool h_line = (y == horizon) || ((gy & 7) == 0);
        const uint16_t grid_col = rgb565(94, 234, 212);
        const uint16_t bg_col = rgb565(12, 10, 28);
        if (h_line) {
            for (int x = 0; x < GAL_W; x++) row[x] = grid_col;
        } else {
            for (int x = 0; x < GAL_W; x++) {
                const int gx = ((x - (GAL_W / 2)) * 22) / dy;
                row[x] = ((gx & 7) == 0) ? grid_col : bg_col;
            }
        }
    }
}

static void render_starfield_row(const gallery_ctx_t *ctx, int y, uint16_t *row) {
    const uint16_t bg = rgb565(8, 10, 18);
    for (int x = 0; x < GAL_W; x++) row[x] = bg;

    for (int i = 0; i < STAR_COUNT; i++) {
        const int32_t z = ctx->stars[i].z;
        const int sx = (GAL_W / 2) + (ctx->stars[i].x * 46) / z;
        const int sy = (GAL_H / 2) + (ctx->stars[i].y * 46) / z;
        if (sx < 1 || sx >= GAL_W - 1 || sy < 1 || sy >= GAL_H - 1) continue;
        if (sy == y || (z < 42 && sy + 1 == y)) {
            const uint8_t br = (uint8_t)(255 - z * 2);
            const uint16_t col = (i & 3) ? rgb565(br, br, 255) : rgb565(94, br, 212);
            row[sx] = col;
            if (z < 42 && sy == y) {
                row[sx + 1] = col;
            }
        }
    }
}

static void render_matrix_row(const gallery_ctx_t *ctx, int y, uint16_t *row) {
    const uint16_t bg = rgb565(4, 10, 8);
    for (int x = 0; x < GAL_W; x++) row[x] = bg;

    const int cell_w = GAL_W / MATRIX_COLS; /* 6 px */
    const int cell_h = 5;
    const int rows = GAL_H / cell_h;        /* 32 rows */
    const int r = y / cell_h;
    const int dy = (y % cell_h) - 1;
    if (r >= rows || dy < 0 || dy >= 3) return;

    for (int c = 0; c < MATRIX_COLS; c++) {
        const int dist = ctx->cols[c].head - r;
        if (dist < 0 || dist >= ctx->cols[c].len) continue;

        uint16_t col;
        if (dist == 0) {
            col = rgb565(225, 255, 240);
        } else {
            const int inten = 235 - (dist * 210) / ctx->cols[c].len;
            col = rgb565(12, (uint8_t)inten, (uint8_t)(inten >> 2));
        }

        const int x0 = c * cell_w + 1;
        const uint32_t glyph = (uint32_t)(c * 31 + r * 17 + dist);
        for (int dx = 0; dx < 4; dx++) {
            if (((glyph >> ((dy * 4 + dx) & 7)) & 3U) != 0U || dist == 0) {
                row[x0 + dx] = col;
            }
        }
    }
}

static void render_fire_row(const gallery_ctx_t *ctx, int y, uint16_t *row) {
    if (!ctx->fire) {
        const uint16_t bg = rgb565(0, 0, 0);
        for (int x = 0; x < GAL_W; x++) row[x] = bg;
        return;
    }
    const int fy = y >> 1;
    const uint8_t *frow = ctx->fire + fy * FIRE_W;
    for (int x = 0; x < FIRE_W; x++) {
        const uint16_t c = ctx->fire_lut[frow[x]];
        row[x * 2] = c;
        row[x * 2 + 1] = c;
    }
}

static void render_mandelbrot_row(int py, uint16_t *row) {
    const int32_t ci = ((py - (GAL_H / 2)) * 320) / (GAL_H / 2);
    for (int px_x = 0; px_x < GAL_W; px_x++) {
        const int32_t cr = ((px_x - (GAL_W * 5 / 8)) * 380) / (GAL_W / 2);
        int32_t zr = 0;
        int32_t zi = 0;
        int iter = 0;
        while (iter < 24) {
            const int32_t zr2 = (zr * zr) >> 8;
            const int32_t zi2 = (zi * zi) >> 8;
            if (zr2 + zi2 > (4 << 8)) break;
            const int32_t nzi = ((zr * zi) >> 7) + ci;
            zr = zr2 - zi2 + cr;
            zi = nzi;
            iter++;
        }
        if (iter == 24) {
            row[px_x] = rgb565(9, 12, 18);
        } else {
            const uint8_t r = (uint8_t)(20 + iter * 9);
            const uint8_t g = (uint8_t)(60 + ((iter * 11) & 127));
            const uint8_t b = (uint8_t)(220 - iter * 6);
            row[px_x] = rgb565(r, g, b);
        }
    }
}

static void render_color_bars_row(int y, uint16_t *row) {
    static const uint16_t bars[8] = {
        0xFFFF, 0xFFE0, 0x07FF, 0x07E0, 0xF81F, 0xF800, 0x001F, 0x0000
    };
    const int bar_h = 118;
    for (int x = 0; x < GAL_W; x++) {
        if (y < bar_h) {
            const int idx = (x * 8) / GAL_W;
            row[x] = bars[idx & 7];
        } else {
            const uint8_t step = (uint8_t)(((x * 16) / GAL_W) * 17);
            row[x] = rgb565(step, step, step);
        }
    }
}

static void render_artwork_row(const gallery_ctx_t *ctx, int art_idx, int src_y, uint16_t *row) {
    if (src_y < 0) src_y = 0;
    if (src_y >= GAL_H) src_y = GAL_H - 1;

    switch (art_idx) {
    case 0: render_aurora_row(ctx, src_y, s_frame, row); break;
    case 1: render_metaballs_row(ctx, src_y, s_frame, row); break;
    case 2: render_sunset_row(src_y, s_frame, row); break;
    case 3: render_starfield_row(ctx, src_y, row); break;
    case 4: render_matrix_row(ctx, src_y, row); break;
    case 5: render_fire_row(ctx, src_y, row); break;
    case 6: render_mandelbrot_row(src_y, row); break;
    default: render_color_bars_row(src_y, row); break;
    }
}

static lv_result_t gal_dec_info_cb(lv_image_decoder_t *decoder,
                                   lv_image_decoder_dsc_t *dsc,
                                   lv_image_header_t *header) {
    (void)decoder;
    if (dsc->src_type != LV_IMAGE_SRC_VARIABLE) return LV_RESULT_INVALID;
    if (dsc->src != &s_gal_src_win && dsc->src != &s_gal_src_fs) {
        return LV_RESULT_INVALID;
    }
    const bool is_fs = (dsc->src == &s_gal_src_fs);
    const uint32_t w = is_fs ? UI_SCREEN_W : GAL_W;
    const uint32_t h = is_fs ? UI_SCREEN_H : GAL_H;
    header->magic = LV_IMAGE_HEADER_MAGIC;
    header->cf = LV_COLOR_FORMAT_RGB565;
    header->flags = 0;
    header->w = w;
    header->h = h;
    header->stride = w * 2U;
    return LV_RESULT_OK;
}

static lv_result_t gal_dec_open_cb(lv_image_decoder_t *decoder,
                                   lv_image_decoder_dsc_t *dsc) {
    (void)decoder;
    if (dsc->src_type != LV_IMAGE_SRC_VARIABLE || !s_ctx || !s_ctx->strip_pixels) {
        return LV_RESULT_INVALID;
    }
    if (dsc->src != &s_gal_src_win && dsc->src != &s_gal_src_fs) {
        return LV_RESULT_INVALID;
    }
    const bool is_fs = (dsc->src == &s_gal_src_fs);
    const uint32_t w = is_fs ? UI_SCREEN_W : GAL_W;
    const uint32_t h = is_fs ? UI_SCREEN_H : GAL_H;
    dsc->decoded = NULL;
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_RGB565;
    dsc->header.w = w;
    dsc->header.h = h;
    dsc->header.stride = w * 2U;
    return LV_RESULT_OK;
}

static lv_result_t gal_dec_get_area_cb(lv_image_decoder_t *decoder,
                                        lv_image_decoder_dsc_t *dsc,
                                        const lv_area_t *full_area,
                                        lv_area_t *decoded_area) {
    (void)decoder;
    if (!s_ctx || !s_ctx->strip_pixels) return LV_RESULT_INVALID;

    const bool is_fs = (dsc->src == &s_gal_src_fs);
    const int32_t dst_w = is_fs ? UI_SCREEN_W : GAL_W;
    const int32_t dst_h = is_fs ? UI_SCREEN_H : GAL_H;

    int32_t y = (decoded_area->y1 == LV_COORD_MIN) ? full_area->y1 : (decoded_area->y2 + 1);
    if (y > full_area->y2 || y >= dst_h) return LV_RESULT_INVALID;

    int32_t max_rows = (int32_t)(s_ctx->strip_bytes / ((size_t)dst_w * sizeof(uint16_t)));
    if (max_rows < 1) return LV_RESULT_INVALID;

    int32_t h = full_area->y2 - y + 1;
    if (h > max_rows) h = max_rows;
    if (y + h > dst_h) h = dst_h - y;

    if (!is_fs) {
        for (int32_t r = 0; r < h; r++) {
            render_artwork_row(s_ctx, s_art_idx, y + r,
                               s_ctx->strip_pixels + (size_t)r * GAL_W);
        }
    } else {
        int last_src_y = -1;
        uint16_t line120[GAL_W];
        for (int32_t r = 0; r < h; r++) {
            const int src_y = (int)((y + r) >> 1);
            uint16_t *dst_row = s_ctx->strip_pixels + (size_t)r * UI_SCREEN_W;
            if (src_y == last_src_y && r > 0) {
                memcpy(dst_row, dst_row - UI_SCREEN_W, UI_SCREEN_W * sizeof(uint16_t));
            } else {
                render_artwork_row(s_ctx, s_art_idx, src_y, line120);
                for (int x = 0; x < GAL_W; x++) {
                    const uint16_t c = line120[x];
                    dst_row[x * 2] = c;
                    dst_row[x * 2 + 1] = c;
                }
                last_src_y = src_y;
            }
        }
    }

    lv_draw_buf_init(&s_ctx->strip_buf, (uint32_t)dst_w, (uint32_t)h,
                     LV_COLOR_FORMAT_RGB565, (uint32_t)dst_w * 2U,
                     s_ctx->strip_pixels, (uint32_t)s_ctx->strip_bytes);

    decoded_area->x1 = 0;
    decoded_area->x2 = dst_w - 1;
    decoded_area->y1 = y;
    decoded_area->y2 = y + h - 1;
    dsc->decoded = &s_ctx->strip_buf;
    return LV_RESULT_OK;
}

static void gal_dec_close_cb(lv_image_decoder_t *decoder, lv_image_decoder_dsc_t *dsc) {
    (void)decoder;
    dsc->decoded = NULL;
}

static void ensure_decoder_registered(void) {
    if (s_decoder_registered) return;
    lv_image_decoder_t *dec = lv_image_decoder_create();
    if (!dec) {
        ESP_LOGE(TAG, "Failed to create Gallery image decoder");
        return;
    }
    lv_image_decoder_set_info_cb(dec, gal_dec_info_cb);
    lv_image_decoder_set_open_cb(dec, gal_dec_open_cb);
    lv_image_decoder_set_get_area_cb(dec, gal_dec_get_area_cb);
    lv_image_decoder_set_close_cb(dec, gal_dec_close_cb);
    s_decoder_registered = true;
}

static void step_dynamic_art(void) {
    if (!s_ctx) return;
    if (s_art_idx == 3) {
        step_starfield(s_ctx);
    } else if (s_art_idx == 4) {
        step_matrix(s_ctx);
    } else if (s_art_idx == ART_FIRE_IDX) {
        step_fire(s_ctx);
    }
}

static void redraw_artwork(void) {
    sync_art_resources();
    if (s_canvas) {
        lv_obj_invalidate(s_canvas);
    }
}

static void refresh_labels(void) {
    if (s_title_lbl) {
        lv_label_set_text(s_title_lbl, i18n_str(ART_NAMES[s_art_idx]));
    }
    if (s_meta_lbl) {
        const char *mode_txt = ART_DYNAMIC[s_art_idx]
                                   ? (s_animate ? i18n_str(STR_GAL_LIVE) : i18n_str(STR_GAL_PAUSED))
                                   : (s_animate ? i18n_str(STR_GAL_SLIDE) : i18n_str(STR_GAL_STATIC));
        lv_label_set_text_fmt(s_meta_lbl, "%d / %d · %s",
                              s_art_idx + 1, ART_COUNT, mode_txt);
        lv_obj_set_style_text_color(s_meta_lbl, ui_accent_color(), 0);
    }
    if (s_fs_lbl) {
        lv_label_set_text_fmt(s_fs_lbl, "%d/%d · %s",
                              s_art_idx + 1, ART_COUNT, i18n_str(ART_NAMES[s_art_idx]));
    }
}

static void show_fs_hud(void) {
    if (!s_fullscreen || !s_fs_pill) return;
    s_fs_hud_ticks = FS_HUD_TICKS;
    lv_obj_set_hidden(s_fs_pill, false);
}

static void apply_layout(void) {
    ui_shell_set_fullscreen(s_fullscreen);

    if (s_fullscreen) {
        if (s_title_lbl) lv_obj_set_hidden(s_title_lbl, true);
        if (s_meta_lbl) lv_obj_set_hidden(s_meta_lbl, true);
        if (s_frame_card) {
            lv_obj_set_size(s_frame_card, UI_SCREEN_W, UI_SCREEN_H);
            lv_obj_set_pos(s_frame_card, 0, 0);
            lv_obj_set_style_radius(s_frame_card, 0, 0);
            lv_obj_set_style_border_width(s_frame_card, 0, 0);
            lv_obj_set_style_pad_all(s_frame_card, 0, 0);
            lv_obj_set_style_bg_color(s_frame_card, lv_color_black(), 0);
        }
        if (s_canvas) {
            lv_image_set_src(s_canvas, &s_gal_src_fs);
            lv_obj_set_size(s_canvas, UI_SCREEN_W, UI_SCREEN_H);
            lv_obj_center(s_canvas);
        }
        show_fs_hud();
    } else {
        s_fs_hud_ticks = 0;
        if (s_fs_pill) lv_obj_set_hidden(s_fs_pill, true);
        if (s_title_lbl) lv_obj_set_hidden(s_title_lbl, false);
        if (s_meta_lbl) lv_obj_set_hidden(s_meta_lbl, false);
        if (s_frame_card) {
            lv_obj_set_size(s_frame_card, GAL_W + 12, GAL_H + 12);
            lv_obj_set_style_radius(s_frame_card, 12, 0);
            lv_obj_set_style_border_width(s_frame_card, 1, 0);
            lv_obj_set_style_pad_all(s_frame_card, 6, 0);
            lv_obj_set_style_bg_color(s_frame_card, ui_card_color(), 0);
            lv_obj_align(s_frame_card, LV_ALIGN_TOP_MID, 0, 10);
        }
        if (s_canvas) {
            lv_image_set_src(s_canvas, &s_gal_src_win);
            lv_obj_set_size(s_canvas, GAL_W, GAL_H);
            lv_obj_center(s_canvas);
        }
    }
    refresh_labels();
}

static void gallery_timer_cb(lv_timer_t *t) {
    (void)t;
    if (s_fullscreen && s_fs_hud_ticks > 0U) {
        s_fs_hud_ticks--;
        if (s_fs_hud_ticks == 0U && s_fs_pill) {
            lv_obj_set_hidden(s_fs_pill, true);
        }
    }

    if (!s_animate) return;
    if (ART_DYNAMIC[s_art_idx]) {
        s_frame++;
        step_dynamic_art();
        if (s_canvas) lv_obj_invalidate(s_canvas);
    } else {
        s_slide_ticks++;
        if (s_slide_ticks >= 50U) {
            s_slide_ticks = 0;
            s_art_idx = (s_art_idx + 1) % ART_COUNT;
            redraw_artwork();
            refresh_labels();
            show_fs_hud();
        }
    }
}

static void gallery_viewport_delete_cb(lv_event_t *e) {
    gallery_ctx_t *ctx = (gallery_ctx_t *)lv_event_get_user_data(e);
    if (!ctx) return;
    if (ctx == s_ctx) {
        s_ctx = NULL;
    }
    free(ctx->fire);
    free(ctx->strip_pixels);
    free(ctx);
}

static void gallery_enter(lv_obj_t *viewport) {
    ensure_decoder_registered();

    s_frame = 0;
    s_slide_ticks = 0;
    s_fullscreen = false;
    s_fs_hud_ticks = 0;

    gallery_ctx_t *ctx = calloc(1, sizeof(gallery_ctx_t));
    uint16_t *strip = NULL;
    size_t strip_bytes = 0;
    if (ctx) {
        static const int32_t CANDIDATE_ROWS[] = { 16, 12, 8, 4 };
        for (size_t i = 0; i < sizeof(CANDIDATE_ROWS) / sizeof(CANDIDATE_ROWS[0]); i++) {
            const size_t try_bytes = (size_t)UI_SCREEN_W * (size_t)CANDIDATE_ROWS[i] * sizeof(uint16_t);
            strip = malloc(try_bytes);
            if (strip) {
                strip_bytes = try_bytes;
                break;
            }
        }
    }
    if (!ctx || !strip) {
        free(strip);
        free(ctx);
        ESP_LOGE(TAG, "Failed to allocate Gallery context/strip");
        lv_obj_t *err = lv_label_create(viewport);
        lv_label_set_text(err, "Alloc failed");
        lv_obj_set_style_text_font(err, &font_sarasa_14, 0);
        lv_obj_set_style_text_color(err, ui_red_color(), 0);
        lv_obj_center(err);
        return;
    }

    ctx->rng = 0x2468ACE1U;
    ctx->strip_pixels = strip;
    ctx->strip_bytes = strip_bytes;
    init_luts(ctx);
    init_stars(ctx);
    init_matrix(ctx);
    s_ctx = ctx;
    lv_obj_add_event_cb(viewport, gallery_viewport_delete_cb, LV_EVENT_DELETE, ctx);

    s_frame_card = ui_create_card(viewport, GAL_W + 12, GAL_H + 12, 12, 6);
    lv_obj_align(s_frame_card, LV_ALIGN_TOP_MID, 0, 10);

    s_canvas = lv_image_create(s_frame_card);
    lv_obj_center(s_canvas);

    s_title_lbl = lv_label_create(viewport);
    lv_obj_set_style_text_font(s_title_lbl, &font_sarasa_18, 0);
    lv_obj_set_style_text_color(s_title_lbl, ui_text_color(), 0);
    lv_obj_align(s_title_lbl, LV_ALIGN_TOP_MID, 0, 194);

    s_meta_lbl = lv_label_create(viewport);
    lv_obj_set_style_text_font(s_meta_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_meta_lbl, LV_ALIGN_TOP_MID, 0, 220);

    s_fs_pill = lv_obj_create(viewport);
    lv_obj_remove_style_all(s_fs_pill);
    lv_obj_set_size(s_fs_pill, LV_SIZE_CONTENT, 24);
    lv_obj_set_style_radius(s_fs_pill, 12, 0);
    lv_obj_set_style_bg_color(s_fs_pill, lv_color_hex(0x0B101B), 0);
    lv_obj_set_style_bg_opa(s_fs_pill, LV_OPA_80, 0);
    lv_obj_set_style_border_width(s_fs_pill, 1, 0);
    lv_obj_set_style_border_color(s_fs_pill, ui_accent_color(), 0);
    lv_obj_set_style_pad_hor(s_fs_pill, 12, 0);
    lv_obj_set_style_pad_ver(s_fs_pill, 3, 0);
    lv_obj_align(s_fs_pill, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_set_hidden(s_fs_pill, true);

    s_fs_lbl = lv_label_create(s_fs_pill);
    lv_obj_set_style_text_font(s_fs_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_fs_lbl, ui_accent_color(), 0);
    lv_obj_center(s_fs_lbl);

    redraw_artwork();
    apply_layout();
    s_timer = lv_timer_create(gallery_timer_cb, 60, NULL);
    ui_shell_set_footer_hint(i18n_str(STR_HINT_GALLERY));
}

static void gallery_exit(void) {
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_fullscreen = false;
    s_frame_card = NULL;
    s_canvas = NULL;
    s_title_lbl = NULL;
    s_meta_lbl = NULL;
    s_fs_pill = NULL;
    s_fs_lbl = NULL;
}

static bool gallery_on_back(void) {
    if (s_fullscreen) {
        s_fullscreen = false;
        apply_layout();
        return true;
    }
    return false;
}

static void gallery_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
        s_fullscreen = !s_fullscreen;
        apply_layout();
        return;
    }
    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP) {
        s_art_idx = (s_art_idx - 1 + ART_COUNT) % ART_COUNT;
        s_slide_ticks = 0;
        redraw_artwork();
        refresh_labels();
        show_fs_hud();
    } else if (btn == BSP_BTN_DOWN) {
        s_art_idx = (s_art_idx + 1) % ART_COUNT;
        s_slide_ticks = 0;
        redraw_artwork();
        refresh_labels();
        show_fs_hud();
    } else if (btn == BSP_BTN_OK) {
        s_animate = !s_animate;
        s_slide_ticks = 0;
        refresh_labels();
        show_fs_hud();
    }
}

static void gallery_preview(char *buf, size_t len) {
    snprintf(buf, len, i18n_str(STR_GAL_ARTWORKS), ART_COUNT);
}

const ui_app_desc_t g_app_gallery = {
    .id = "gallery",
    .title_id = STR_APP_GALLERY,
    .subtitle_id = STR_SUB_GALLERY,
    .icon = LV_SYMBOL_IMAGE,
    .badge_color = 0x8B5CF6,
    .enter = gallery_enter,
    .exit = gallery_exit,
    .on_key = gallery_on_key,
    .on_tick = NULL,
    .preview = gallery_preview,
    .on_back = gallery_on_back,
};
