#pragma once

#include <stdint.h>

#define MIDI_PIANO_ZONE_COUNT 6U
#define MIDI_PIANO_SAMPLE_HZ  22050U
#define MIDI_PIANO_ENV_STEP   16U

typedef struct {
    const int16_t *samples;
    uint32_t loop_start;
    uint32_t loop_end;
} midi_piano_zone_t;

extern const midi_piano_zone_t g_piano_zones[MIDI_PIANO_ZONE_COUNT];
extern const uint8_t g_piano_note_zone[128];
extern const uint32_t g_piano_note_inc_q16[128];
extern const uint16_t g_piano_note_decay_q15[128];
