#pragma once

#include <stdint.h>

#define PET_SPRITE_W          96U
#define PET_SPRITE_H          96U
#define PET_SPRITE_ANIM_COUNT 5U

typedef struct {
    uint16_t rgb565;
    uint8_t alpha;
} pet_pal_entry_t;

typedef struct {
    const uint8_t *rle;
    uint32_t rle_size;
} pet_sprite_frame_t;

typedef struct {
    uint8_t frame_count;
    uint16_t frame_ms;
    const pet_sprite_frame_t *frames;
} pet_sprite_anim_t;

typedef struct {
    uint16_t width;
    uint16_t height;
    const pet_pal_entry_t *palette;
    const pet_sprite_anim_t *anims;
} pet_sprite_sheet_t;

extern const pet_sprite_sheet_t g_pet_rosmon_sheet;
