#include "pet_sprite_dec.h"

static inline uint16_t blend_rgb565(uint16_t fg, uint16_t bg, uint8_t alpha) {
    if (alpha >= 250U) return fg;
    if (alpha <= 4U) return bg;

    const uint32_t fr = (fg >> 11) & 0x1FU;
    const uint32_t fg_ = (fg >> 5) & 0x3FU;
    const uint32_t fb = fg & 0x1FU;

    const uint32_t br = (bg >> 11) & 0x1FU;
    const uint32_t bg_ = (bg >> 5) & 0x3FU;
    const uint32_t bb = bg & 0x1FU;

    const uint32_t a = alpha;
    const uint32_t inv = 255U - a;

    const uint32_t r = (fr * a + br * inv + 127U) / 255U;
    const uint32_t g = (fg_ * a + bg_ * inv + 127U) / 255U;
    const uint32_t b = (fb * a + bb * inv + 127U) / 255U;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline uint16_t darken_rgb565(uint16_t c, uint32_t num, uint32_t den) {
    const uint32_t r = (((c >> 11) & 0x1FU) * num) / den;
    const uint32_t g = (((c >> 5) & 0x3FU) * num) / den;
    const uint32_t b = ((c & 0x1FU) * num) / den;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

bool pet_sprite_decode_rgb565(const pet_sprite_sheet_t *sheet,
                              uint8_t anim_id,
                              uint8_t frame_idx,
                              uint16_t bg_rgb565,
                              bool mirror_x,
                              uint8_t shadow_y_center,
                              uint16_t *dst_rgb565) {
    if (!sheet || !dst_rgb565 || !sheet->palette || !sheet->anims) return false;
    if (anim_id >= PET_SPRITE_ANIM_COUNT) return false;
    const pet_sprite_anim_t *anim = &sheet->anims[anim_id];
    if (!anim->frames || anim->frame_count == 0U) return false;
    if (frame_idx >= anim->frame_count) frame_idx = (uint8_t)(frame_idx % anim->frame_count);

    const uint16_t w = sheet->width;
    const uint16_t h = sheet->height;
    const uint32_t total = (uint32_t)w * (uint32_t)h;
    const pet_pal_entry_t *pal = sheet->palette;

    /* Fill background + soft elliptical floor shadow */
    const uint16_t sh_color = darken_rgb565(bg_rgb565, 3U, 5U);
    const int32_t cx = (int32_t)w / 2;
    const int32_t cy = (int32_t)shadow_y_center;
    const int32_t rx = 24;
    const int32_t ry = 5;

    for (uint16_t y = 0; y < h; y++) {
        uint16_t *row = dst_rgb565 + (uint32_t)y * w;
        const int32_t dy = (int32_t)y - cy;
        if (dy < -ry || dy > ry) {
            for (uint16_t x = 0; x < w; x++) row[x] = bg_rgb565;
        } else {
            const int32_t dy_norm = (dy * dy * 256) / (ry * ry);
            for (uint16_t x = 0; x < w; x++) {
                const int32_t dx = (int32_t)x - cx;
                if (dx < -rx || dx > rx) {
                    row[x] = bg_rgb565;
                } else {
                    const int32_t d = (dx * dx * 256) / (rx * rx) + dy_norm;
                    row[x] = (d <= 256) ? sh_color : bg_rgb565;
                }
            }
        }
    }

    const uint8_t *rle = anim->frames[frame_idx].rle;
    const uint32_t rle_sz = anim->frames[frame_idx].rle_size;
    if (!rle || rle_sz == 0U) return false;

    uint32_t pos = 0;
    uint32_t px = 0;

    while (pos < rle_sz && px < total) {
        const uint8_t tag = rle[pos++];
        if (tag == 0x00U) {
            if (pos >= rle_sz) return false;
            const uint32_t cnt = rle[pos++];
            px += cnt;
        } else if (tag & 0x80U) {
            if (pos >= rle_sz) return false;
            const uint32_t cnt = (uint32_t)(tag & 0x7FU) + 1U;
            const uint8_t pidx = rle[pos++];
            const pet_pal_entry_t pe = pal[pidx];
            if (pe.alpha <= 4U) {
                px += cnt;
            } else {
                for (uint32_t k = 0; k < cnt && px < total; k++, px++) {
                    const uint32_t y = px / w;
                    const uint32_t x = px % w;
                    const uint32_t dx = mirror_x ? (uint32_t)(w - 1U - x) : x;
                    uint16_t *cell = &dst_rgb565[y * w + dx];
                    *cell = blend_rgb565(pe.rgb565, *cell, pe.alpha);
                }
            }
        } else {
            const uint32_t cnt = tag;
            if (pos + cnt > rle_sz) return false;
            for (uint32_t k = 0; k < cnt && px < total; k++, px++) {
                const uint8_t pidx = rle[pos++];
                if (pidx == 0U) continue;
                const pet_pal_entry_t pe = pal[pidx];
                if (pe.alpha <= 4U) continue;
                const uint32_t y = px / w;
                const uint32_t x = px % w;
                const uint32_t dx = mirror_x ? (uint32_t)(w - 1U - x) : x;
                uint16_t *cell = &dst_rgb565[y * w + dx];
                *cell = blend_rgb565(pe.rgb565, *cell, pe.alpha);
            }
        }
    }

    return px == total;
}
