#include "ui_app.h"
#include "ui_theme.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define GAL_W        160
#define GAL_H        128
#define ART_COUNT    5
#define STAR_COUNT   48

typedef struct {
    int32_t x;
    int32_t y;
    int32_t z;
} star_t;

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

static const char *const ART_NAMES[ART_COUNT] = {
    "Aurora Wave",
    "Mandelbrot Relic",
    "Sunset Grid",
    "Starfield Warp",
    "Color Calibration",
};

static const bool ART_DYNAMIC[ART_COUNT] = { true, false, false, true, false };

static int s_art_idx = 0;
static bool s_animate = true;
static uint32_t s_frame = 0;
static uint32_t s_slide_ticks = 0;

static uint16_t *s_buf = NULL;
static lv_obj_t *s_canvas = NULL;
static lv_obj_t *s_title_lbl = NULL;
static lv_obj_t *s_meta_lbl = NULL;
static lv_timer_t *s_timer = NULL;
static star_t s_stars[STAR_COUNT];

static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((uint16_t)(r >> 3) << 11) |
                      ((uint16_t)(g >> 2) << 5) |
                      ((uint16_t)(b >> 3)));
}

static inline int32_t isin(int32_t idx) {
    return SIN64[(uint32_t)idx & 63U];
}

static void init_stars(void) {
    uint32_t rng = 0x13579BDFU;
    for (int i = 0; i < STAR_COUNT; i++) {
        rng = rng * 1664525U + 1013904223U;
        s_stars[i].x = (int32_t)((rng >> 16) % 240U) - 120;
        rng = rng * 1664525U + 1013904223U;
        s_stars[i].y = (int32_t)((rng >> 16) % 200U) - 100;
        s_stars[i].z = 8 + (i * 2);
    }
}

static void render_aurora(uint16_t *px, uint32_t frame) {
    const int32_t t1 = (int32_t)(frame & 63U);
    const int32_t t2 = (int32_t)((frame * 2U) & 63U);
    for (int y = 0; y < GAL_H; y++) {
        const int32_t sy = isin((y >> 1) - t1);
        for (int x = 0; x < GAL_W; x++) {
            const int32_t v1 = isin((x >> 1) + t1);
            const int32_t v2 = isin(((x + y) >> 2) + t2);
            const int32_t wave = (v1 + sy + v2) / 3 + 128; /* 0..255 */
            const uint8_t r = (uint8_t)((wave > 140) ? (wave - 140) : 12);
            const uint8_t g = (uint8_t)((wave * 3) >> 2);
            const uint8_t b = (uint8_t)(80 + (wave >> 1));
            px[y * GAL_W + x] = rgb565(r, g, b);
        }
    }
}

static void render_mandelbrot(uint16_t *px) {
    for (int py = 0; py < GAL_H; py++) {
        const int32_t ci = ((py - (GAL_H / 2)) * 260) / (GAL_H / 2); /* Q8 */
        for (int px_x = 0; px_x < GAL_W; px_x++) {
            const int32_t cr = ((px_x - (GAL_W * 5 / 8)) * 380) / (GAL_W / 2); /* Q8 */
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
                px[py * GAL_W + px_x] = rgb565(9, 12, 18);
            } else {
                const uint8_t r = (uint8_t)(20 + iter * 9);
                const uint8_t g = (uint8_t)(60 + ((iter * 11) & 127));
                const uint8_t b = (uint8_t)(220 - iter * 6);
                px[py * GAL_W + px_x] = rgb565(r, g, b);
            }
        }
    }
}

static void render_sunset_grid(uint16_t *px) {
    const int horizon = 74;
    const int sun_cx = GAL_W / 2;
    const int sun_cy = 50;
    const int sun_r2 = 28 * 28;

    for (int y = 0; y < GAL_H; y++) {
        for (int x = 0; x < GAL_W; x++) {
            if (y < horizon) {
                const int dx = x - sun_cx;
                const int dy = y - sun_cy;
                if (dx * dx + dy * dy <= sun_r2 && ((y < 46) || ((y & 3) != 0))) {
                    const uint8_t g = (uint8_t)(235 - (y * 2));
                    px[y * GAL_W + x] = rgb565(255, g, 56);
                } else {
                    const uint8_t r = (uint8_t)(24 + y * 2);
                    const uint8_t g = (uint8_t)(12 + (y >> 1));
                    const uint8_t b = (uint8_t)(68 + y);
                    px[y * GAL_W + x] = rgb565(r, g, b);
                }
            } else {
                const int dy = y - horizon + 4;
                const int gx = ((x - (GAL_W / 2)) * 24) / dy;
                const bool v_line = ((gx & 7) == 0);
                const bool h_line = ((y == horizon) || ((dy & 7) == 0));
                if (v_line || h_line) {
                    px[y * GAL_W + x] = rgb565(94, 234, 212);
                } else {
                    px[y * GAL_W + x] = rgb565(12, 10, 28);
                }
            }
        }
    }
}

static void render_starfield(uint16_t *px) {
    const uint16_t bg = rgb565(8, 10, 18);
    for (int i = 0; i < GAL_W * GAL_H; i++) px[i] = bg;

    for (int i = 0; i < STAR_COUNT; i++) {
        s_stars[i].z -= 3;
        if (s_stars[i].z <= 2) {
            s_stars[i].z = 104;
        }
        const int sx = (GAL_W / 2) + (s_stars[i].x * 48) / s_stars[i].z;
        const int sy = (GAL_H / 2) + (s_stars[i].y * 48) / s_stars[i].z;
        if (sx >= 1 && sx < GAL_W - 1 && sy >= 1 && sy < GAL_H - 1) {
            const uint8_t br = (uint8_t)(255 - s_stars[i].z * 2);
            const uint16_t col = (i & 3) ? rgb565(br, br, 255) : rgb565(94, br, 212);
            px[sy * GAL_W + sx] = col;
            if (s_stars[i].z < 40) {
                px[sy * GAL_W + sx + 1] = col;
                px[(sy + 1) * GAL_W + sx] = col;
            }
        }
    }
}

static void render_color_bars(uint16_t *px) {
    static const uint16_t bars[8] = {
        0xFFFF, 0xFFE0, 0x07FF, 0x07E0, 0xF81F, 0xF800, 0x001F, 0x0000
    };
    const int bar_h = 96;
    for (int y = 0; y < GAL_H; y++) {
        for (int x = 0; x < GAL_W; x++) {
            if (y < bar_h) {
                const int idx = (x * 8) / GAL_W;
                px[y * GAL_W + x] = bars[idx & 7];
            } else {
                const uint8_t step = (uint8_t)(((x * 16) / GAL_W) * 17);
                px[y * GAL_W + x] = rgb565(step, step, step);
            }
        }
    }
}

static void redraw_artwork(void) {
    if (!s_buf || !s_canvas) return;
    switch (s_art_idx) {
    case 0: render_aurora(s_buf, s_frame); break;
    case 1: render_mandelbrot(s_buf); break;
    case 2: render_sunset_grid(s_buf); break;
    case 3: render_starfield(s_buf); break;
    default: render_color_bars(s_buf); break;
    }
    lv_obj_invalidate(s_canvas);
}

static void refresh_labels(void) {
    if (s_title_lbl) {
        lv_label_set_text(s_title_lbl, ART_NAMES[s_art_idx]);
    }
    if (s_meta_lbl) {
        const char *mode_txt = ART_DYNAMIC[s_art_idx]
                                   ? (s_animate ? "LIVE" : "PAUSED")
                                   : (s_animate ? "SLIDESHOW" : "STATIC");
        lv_label_set_text_fmt(s_meta_lbl, "%d / %d · %s",
                              s_art_idx + 1, ART_COUNT, mode_txt);
        lv_obj_set_style_text_color(s_meta_lbl, ui_accent_color(), 0);
    }
}

static void gallery_timer_cb(lv_timer_t *t) {
    (void)t;
    if (!s_animate) return;
    if (ART_DYNAMIC[s_art_idx]) {
        s_frame++;
        redraw_artwork();
    } else {
        s_slide_ticks++;
        if (s_slide_ticks >= 50U) { /* ~3.0s at 60ms */
            s_slide_ticks = 0;
            s_art_idx = (s_art_idx + 1) % ART_COUNT;
            redraw_artwork();
            refresh_labels();
        }
    }
}

static void gallery_viewport_delete_cb(lv_event_t *e) {
    uint16_t *buf = (uint16_t *)lv_event_get_user_data(e);
    free(buf);
}

static void gallery_enter(lv_obj_t *viewport) {
    s_frame = 0;
    s_slide_ticks = 0;
    init_stars();

    s_buf = malloc((size_t)GAL_W * GAL_H * sizeof(uint16_t));
    if (!s_buf) {
        lv_obj_t *err = lv_label_create(viewport);
        lv_label_set_text(err, "Canvas alloc failed");
        lv_obj_set_style_text_font(err, &font_harmony_14, 0);
        lv_obj_set_style_text_color(err, lv_color_hex(UI_RED), 0);
        lv_obj_center(err);
        return;
    }

    lv_obj_add_event_cb(viewport, gallery_viewport_delete_cb, LV_EVENT_DELETE, s_buf);

    lv_obj_t *frame = ui_create_card(viewport, GAL_W + 12, GAL_H + 12, 12, 6);
    lv_obj_align(frame, LV_ALIGN_TOP_MID, 0, 10);

    s_canvas = lv_canvas_create(frame);
    lv_canvas_set_buffer(s_canvas, s_buf, GAL_W, GAL_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_center(s_canvas);

    s_title_lbl = lv_label_create(viewport);
    lv_obj_set_style_text_font(s_title_lbl, &font_harmony_18, 0);
    lv_obj_set_style_text_color(s_title_lbl, lv_color_hex(UI_TEXT), 0);
    lv_obj_align(s_title_lbl, LV_ALIGN_TOP_MID, 0, 158);

    s_meta_lbl = lv_label_create(viewport);
    lv_obj_set_style_text_font(s_meta_lbl, &font_harmony_14, 0);
    lv_obj_align(s_meta_lbl, LV_ALIGN_TOP_MID, 0, 184);

    lv_obj_t *hint = lv_label_create(viewport);
    lv_label_set_text(hint, "UP/DN Art · OK Animate");
    lv_obj_set_style_text_font(hint, &font_harmony_14, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(UI_TEXT_DIM), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -6);

    redraw_artwork();
    refresh_labels();
    s_timer = lv_timer_create(gallery_timer_cb, 60, NULL);
    ui_shell_set_footer_hint("UP/DN Art · Hold Back");
}

static void gallery_exit(void) {
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    /* s_buf is freed in gallery_viewport_delete_cb so slide-out animations stay valid */
    s_buf = NULL;
    s_canvas = NULL;
    s_title_lbl = NULL;
    s_meta_lbl = NULL;
}

static void gallery_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
        s_frame = 0;
        s_slide_ticks = 0;
        init_stars();
        redraw_artwork();
        return;
    }
    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP) {
        s_art_idx = (s_art_idx - 1 + ART_COUNT) % ART_COUNT;
        s_slide_ticks = 0;
        redraw_artwork();
        refresh_labels();
    } else if (btn == BSP_BTN_DOWN) {
        s_art_idx = (s_art_idx + 1) % ART_COUNT;
        s_slide_ticks = 0;
        redraw_artwork();
        refresh_labels();
    } else if (btn == BSP_BTN_OK) {
        s_animate = !s_animate;
        s_slide_ticks = 0;
        refresh_labels();
    }
}

static void gallery_preview(char *buf, size_t len) {
    snprintf(buf, len, "%d Artworks", ART_COUNT);
}

const ui_app_desc_t g_app_gallery = {
    .id = "gallery",
    .title = "Gallery",
    .subtitle = "Procedural Canvas",
    .icon = LV_SYMBOL_IMAGE,
    .badge_color = 0xA78BFA,
    .enter = gallery_enter,
    .exit = gallery_exit,
    .on_key = gallery_on_key,
    .on_tick = NULL,
    .preview = gallery_preview,
};
