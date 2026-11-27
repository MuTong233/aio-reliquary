#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MIDI_SYNTH_SAMPLE_HZ   22050U
#define MIDI_SYNTH_MAX_TRACKS  16U
#define MIDI_SYNTH_MAX_VOICES  12U
#define MIDI_SYNTH_VIS_BANDS   12U
#define MIDI_SYNTH_ENV_STEP    16U

typedef struct {
    const uint8_t *ptr;
    const uint8_t *end;
    uint32_t next_tick;
    uint8_t running_status;
    bool ended;
} midi_track_cursor_t;

typedef struct {
    bool active;
    bool releasing;
    bool sustained;
    uint8_t ch;
    uint8_t note;
    uint8_t zone_idx;
    uint8_t attack_step;
    uint32_t phase_q16;
    uint32_t phase_inc_q16;
    uint16_t env_q15;
    uint16_t gain_q15;
    uint16_t decay_mul_q15;
    uint32_t age;
} midi_voice_t;

typedef struct {
    uint8_t volume;
    uint8_t expression;
    bool sustain;
    int16_t pitch_bend;
} midi_channel_state_t;

typedef struct {
    uint32_t pos_ms;
    uint32_t total_ms;
    uint8_t active_voices;
    uint8_t peak_pct;
    uint8_t bands[MIDI_SYNTH_VIS_BANDS];
    bool finished;
} midi_synth_status_t;

typedef struct midi_synth_t {
    const uint8_t *data;
    size_t size;
    uint16_t ppqn;
    uint16_t track_count;
    uint32_t tempo_us;
    uint32_t total_ms;

    uint32_t cur_tick;
    uint32_t samples_per_tick_q16;
    uint32_t samples_until_tick_q16;
    uint64_t rendered_frames;
    uint32_t voice_seq;
    uint32_t tail_frames;
    uint8_t env_step_acc;
    bool tracks_done;
    bool finished;

    midi_track_cursor_t tracks[MIDI_SYNTH_MAX_TRACKS];
    midi_channel_state_t channels[16];
    midi_voice_t voices[MIDI_SYNTH_MAX_VOICES];
    uint8_t vis_bands[MIDI_SYNTH_VIS_BANDS];
} midi_synth_t;

bool midi_synth_load(midi_synth_t *s, const uint8_t *data, size_t size, uint32_t total_ms_hint);
uint32_t midi_synth_calc_duration_ms(const uint8_t *data, size_t size);
void midi_synth_reset(midi_synth_t *s);
void midi_synth_all_notes_off(midi_synth_t *s);
size_t midi_synth_render(midi_synth_t *s, int16_t *out_pcm, size_t frames,
                         midi_synth_status_t *status_out);
