#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *title;
    const uint8_t *data;
    uint32_t size;
    uint32_t duration_ms;
    uint16_t note_count;
} midi_track_info_t;

extern const midi_track_info_t g_midi_tracks[];
extern const size_t g_midi_track_count;
