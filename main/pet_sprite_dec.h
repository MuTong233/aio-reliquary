#pragma once

#include "pet_rosmon_sprites.h"
#include <stdbool.h>
#include <stdint.h>

static inline uint16_t pet_rgb888_to_565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((uint16_t)(r >> 3) << 11) |
                      ((uint16_t)(g >> 2) << 5) |
                      ((uint16_t)(b >> 3)));
}

/* Decode an RLE-I8 frame into a WxH RGB565 buffer composited onto bg_rgb565.
 * When mirror_x is true, each row is horizontally flipped.
 * Draws a subtle grounded floor shadow at shadow_y_center (e.g. 76 for stand, 88 for sit/sleep).
 */
bool pet_sprite_decode_rgb565(const pet_sprite_sheet_t *sheet,
                              uint8_t anim_id,
                              uint8_t frame_idx,
                              uint16_t bg_rgb565,
                              bool mirror_x,
                              uint8_t shadow_y_center,
                              uint16_t *dst_rgb565);
