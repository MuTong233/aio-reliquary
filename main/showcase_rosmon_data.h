#pragma once

#include <stdint.h>

#define SHOWCASE_W             240U
#define SHOWCASE_H             320U
#define SHOWCASE_FRAME_COUNT   24U
#define SHOWCASE_SUBFRAMES     6U
#define SHOWCASE_TICK_MS       44U
#define SHOWCASE_FRAME_MS      264U
#define SHOWCASE_LOD0_ANCHOR_X 106
#define SHOWCASE_LOD0_ANCHOR_Y 170
#define SHOWCASE_LOD1_ZOOM_Q8  551U

typedef struct {
    const uint16_t *pal;
    const uint8_t *pixels;
} showcase_frame_t;

extern const showcase_frame_t g_showcase_full[SHOWCASE_FRAME_COUNT];
extern const showcase_frame_t g_showcase_focus[SHOWCASE_FRAME_COUNT];
