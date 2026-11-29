#include "midi_piano_bank.h"
#include "midi_synth.h"
#include "midi_tracks.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_piano_bank(void) {
    uint32_t total_samples = 0;
    for (size_t z = 0; z < MIDI_PIANO_ZONE_COUNT; z++) {
        const midi_piano_zone_t *zone = &g_piano_zones[z];
        assert(zone->samples != NULL);
        assert(zone->loop_start < zone->loop_end);
        assert(zone->samples[zone->loop_end] == zone->samples[zone->loop_start]);
        total_samples += zone->loop_end + 1U;
    }
    assert(total_samples * sizeof(int16_t) < 200000U);

    for (int note = 0; note < 128; note++) {
        assert(g_piano_note_zone[note] < MIDI_PIANO_ZONE_COUNT);
        assert(g_piano_note_inc_q16[note] > 0U);
        assert(g_piano_note_decay_q15[note] > 0U && g_piano_note_decay_q15[note] < 32768U);
        if (note > 0 && g_piano_note_zone[note] == g_piano_note_zone[note - 1]) {
            assert(g_piano_note_inc_q16[note] >= g_piano_note_inc_q16[note - 1]);
        }
    }
    printf("  piano_bank: PASS (6 zones, %u B)\n", (unsigned)(total_samples * sizeof(int16_t)));
}

static void test_embedded_tracks(void) {
    assert(g_midi_track_count == 15U);
    midi_synth_t *s = calloc(1, sizeof(midi_synth_t));
    assert(s != NULL);
    int16_t pcm[256];

    for (size_t i = 0; i < g_midi_track_count; i++) {
        const midi_track_info_t *tr = &g_midi_tracks[i];
        assert(tr->title != NULL && tr->title[0] != '\0');
        assert(tr->data != NULL && tr->size > 14U);
        assert(tr->duration_ms > 30000U);
        assert(tr->note_count > 100U);
        assert(midi_synth_calc_duration_ms(tr->data, tr->size) == tr->duration_ms);

        assert(midi_synth_load(s, tr->data, tr->size, tr->duration_ms));

        /* Render full song up to 35000 blocks (~406 s) */
        const size_t max_blocks = 35000U;
        uint64_t abs_sum = 0;
        int32_t max_amp = 0;
        uint8_t band_seen = 0;
        bool saw_finished = false;
        midi_synth_status_t st;

        for (size_t b = 0; b < max_blocks; b++) {
            midi_synth_render(s, pcm, 256U, &st);
            for (size_t k = 0; k < 256U; k++) {
                int32_t v = pcm[k] < 0 ? -pcm[k] : pcm[k];
                abs_sum += (uint64_t)v;
                if (v > max_amp) max_amp = v;
            }
            for (size_t j = 0; j < MIDI_SYNTH_VIS_BANDS; j++) {
                if (st.bands[j] > 0U) band_seen |= (uint8_t)(1U << (j < 8U ? j : 7U));
            }
            if (st.finished) {
                saw_finished = true;
                break;
            }
        }

        assert(abs_sum > 1000000ULL);
        assert(max_amp > 1000 && max_amp <= 22000);
        assert(band_seen != 0U);
        assert(saw_finished);
        assert(st.pos_ms >= tr->duration_ms - 500U);
        printf("  track[%zu] %-18s: PASS (dur=%ums peak=%d finished=%d)\n",
               i, tr->title, (unsigned)tr->duration_ms, (int)max_amp, (int)saw_finished);
    }
    free(s);
}

static uint64_t rms_energy(const int16_t *pcm, size_t n) {
    uint64_t acc = 0;
    for (size_t i = 0; i < n; i++) {
        int32_t v = pcm[i];
        acc += (uint64_t)(v * v);
    }
    return acc / n;
}

static void test_synthetic_midi_features(void) {
    /* Format 0 MIDI at 480 PPQN, 500000 us/beat (120 BPM):
     * t=0:   CC64=127 (sustain down), NoteOn C4 (60) vel=100
     * t=240: NoteOff C4 (60) (held by sustain!)
     * t=960: CC64=0 (sustain up -> starts release)
     * t=1920: Tempo=250000 (240 BPM), CC7=32 (quarter volume), NoteOn E4 (64) vel=100
     * t=2400: NoteOff 0x90 vel=0 E4 (64)
     * t=2400: End of Track
     */
    static const uint8_t smf[] = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x01, 0xE0,
        'M', 'T', 'r', 'k', 0, 0, 0, 43,
        0x00, 0xB0, 64, 127,
        0x00, 0x90, 60, 100,
        0x81, 0x70, 0x80, 60, 0x40,           /* +240 ticks */
        0x85, 0x50, 0xB0, 64, 0,              /* +720 ticks (t=960) */
        0x87, 0x40, 0xFF, 0x51, 3, 0x03, 0xD0, 0x90, /* +960 ticks (t=1920), 250000 us */
        0x00, 0xB0, 7, 32,
        0x00, 0x90, 64, 100,
        0x83, 0x60, 0x90, 64, 0,              /* +480 ticks (t=2400) */
        0x00, 0xFF, 0x2F, 0x00,
    };

    const uint32_t dur = midi_synth_calc_duration_ms(smf, sizeof(smf));
    /* 1920 ticks at 120 BPM (480 ppqn) = 2000 ms; +480 ticks at 240 BPM = 250 ms -> 2250 ms */
    assert(dur == 2250U);

    midi_synth_t *s = calloc(1, sizeof(midi_synth_t));
    assert(s != NULL);
    assert(midi_synth_load(s, smf, sizeof(smf), 0U));
    assert(s->total_ms == 2250U);

    int16_t pcm[256];
    midi_synth_status_t st;

    /* At t ~ 600 ms (after NoteOff at 250 ms, before sustain release at 1000 ms), voice must still be sustained */
    for (int i = 0; i < 52; i++) {
        midi_synth_render(s, pcm, 256U, &st);
    }
    assert(st.active_voices == 1U);
    assert(rms_energy(pcm, 256U) > 1000ULL);

    /* Render until finished */
    bool done = false;
    for (int i = 0; i < 500; i++) {
        midi_synth_render(s, pcm, 256U, &st);
        if (st.finished) {
            done = true;
            break;
        }
    }
    assert(done);

    /* 20-voice polyphony stress test (should steal cleanly without overflowing 16 voices) */
    uint8_t poly[256];
    size_t p = 0;
    const uint8_t hdr[] = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x01, 0xE0,
                            'M', 'T', 'r', 'k', 0, 0, 0, 84 };
    memcpy(poly + p, hdr, sizeof(hdr));
    p += sizeof(hdr);
    for (uint8_t n = 48; n < 68; n++) {
        poly[p++] = 0x00;
        poly[p++] = 0x90;
        poly[p++] = n;
        poly[p++] = 110;
    }
    poly[p++] = 0x00;
    poly[p++] = 0xFF;
    poly[p++] = 0x2F;
    poly[p++] = 0x00;

    assert(midi_synth_load(s, poly, p, 0U));
    midi_synth_render(s, pcm, 256U, &st);
    assert(st.active_voices == MIDI_SYNTH_MAX_VOICES);
    assert(rms_energy(pcm, 256U) > 5000ULL);

    free(s);
    printf("  synthetic_features: PASS (CC64 sustain, CC7 vol, tempo, 20-voice steal)\n");
}

int main(void) {
    printf("test_midi_synth:\n");
    test_piano_bank();
    test_embedded_tracks();
    test_synthetic_midi_features();
    printf("test_midi_synth: PASS\n");
    return 0;
}
