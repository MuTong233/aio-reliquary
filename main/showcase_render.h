#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SHOWCASE_ZOOM_MIN_Q8   256U /* 1.00x Full */
#define SHOWCASE_ZOOM_MID_Q8   370U /* 1.45x Mid */
#define SHOWCASE_ZOOM_FOCUS_Q8 551U /* 2.15x Focus (LOD1 native) */
#define SHOWCASE_ZOOM_CLOSE_Q8 690U /* 2.70x Close-Up */

/* Render y_count rows starting at y_start into dst_rgb565 (width = SHOWCASE_W). */
void showcase_render_strip(uint8_t frame_idx, uint8_t next_frame_idx, uint8_t blend_q5,
                           uint16_t zoom_q8, bool high_quality,
                           int32_t y_start, int32_t y_count,
                           uint16_t *dst_rgb565);

/* Returns 0 on Rosmontis's birthday (July 6), or days remaining (1..366) until next July 6. */
int showcase_days_until_birthday(int year, int month_1_12, int day_1_31);
