#include "midi_synth.h"
#include "midi_piano_bank.h"
#include <string.h>

#define MIDI_RELEASE_MUL_Q15  32150U  /* ~260 ms to -60 dB at 22050 Hz / 16-sample step */
#define MIDI_FAST_REL_Q15     29000U  /* ~42 ms fast release on re-trigger / all notes off */
#define MIDI_TAIL_MAX_FRAMES  (MIDI_SYNTH_SAMPLE_HZ * 2U)

static uint16_t read_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static bool read_vlq(const uint8_t **ptr, const uint8_t *end, uint32_t *out) {
    uint32_t val = 0;
    const uint8_t *p = *ptr;
    for (int i = 0; i < 4; i++) {
        if (p >= end) {
            *ptr = end;
            return false;
        }
        const uint8_t b = *p++;
        val = (val << 7) | (uint32_t)(b & 0x7FU);
        if ((b & 0x80U) == 0U) {
            *ptr = p;
            *out = val;
            return true;
        }
    }
    *ptr = p;
    *out = val;
    return true;
}

static void update_tempo_timing(midi_synth_t *s, uint32_t tempo_us) {
    if (tempo_us == 0U) tempo_us = 500000U;
    s->tempo_us = tempo_us;
    const uint64_t num = ((uint64_t)tempo_us * (uint64_t)MIDI_SYNTH_SAMPLE_HZ) << 16;
    const uint64_t den = (uint64_t)s->ppqn * 1000000ULL;
    uint32_t spt = (uint32_t)(den > 0ULL ? (num / den) : 65536ULL);
    if (spt < 1U) spt = 1U;
    s->samples_per_tick_q16 = spt;
}

static void init_channels(midi_synth_t *s) {
    for (int i = 0; i < 16; i++) {
        s->channels[i].volume = 100U;
        s->channels[i].expression = 127U;
        s->channels[i].sustain = false;
        s->channels[i].pitch_bend = 0;
    }
}

static void prime_track_delta(midi_track_cursor_t *tc) {
    if (tc->ended || tc->ptr >= tc->end) {
        tc->ended = true;
        return;
    }
    uint32_t delta = 0;
    if (!read_vlq(&tc->ptr, tc->end, &delta)) {
        tc->ended = true;
        return;
    }
    tc->next_tick += delta;
}

static bool parse_smf_headers(const uint8_t *data, size_t size,
                              uint16_t *out_ppqn, uint16_t *out_ntrk,
                              midi_track_cursor_t *tracks) {
    if (!data || size < 14U) return false;
    if (memcmp(data, "MThd", 4) != 0) return false;
    const uint32_t hdr_len = read_be32(data + 4);
    if (hdr_len < 6U || (size_t)(8U + hdr_len) > size) return false;

    const uint16_t fmt = read_be16(data + 8);
    const uint16_t ntrk = read_be16(data + 10);
    const uint16_t div = read_be16(data + 12);
    if ((fmt != 0U && fmt != 1U) || ntrk == 0U || (div & 0x8000U) != 0U || div == 0U) {
        return false;
    }

    size_t pos = 8U + (size_t)hdr_len;
    uint16_t loaded = 0;
    for (uint16_t i = 0; i < ntrk && loaded < MIDI_SYNTH_MAX_TRACKS; i++) {
        if (pos + 8U > size) break;
        if (memcmp(data + pos, "MTrk", 4) != 0) return false;
        const uint32_t tlen = read_be32(data + pos + 4);
        pos += 8U;
        if (pos + (size_t)tlen > size) {
            return false;
        }
        tracks[loaded].ptr = data + pos;
        tracks[loaded].end = data + pos + tlen;
        tracks[loaded].next_tick = 0U;
        tracks[loaded].running_status = 0U;
        tracks[loaded].ended = false;
        prime_track_delta(&tracks[loaded]);
        loaded++;
        pos += (size_t)tlen;
    }

    if (loaded == 0U) return false;
    *out_ppqn = div;
    *out_ntrk = loaded;
    return true;
}

uint32_t midi_synth_calc_duration_ms(const uint8_t *data, size_t size) {
    midi_track_cursor_t tracks[MIDI_SYNTH_MAX_TRACKS];
    uint16_t ppqn = 480U;
    uint16_t ntrk = 0U;
    if (!parse_smf_headers(data, size, &ppqn, &ntrk, tracks)) {
        return 0U;
    }

    uint32_t cur_tempo = 500000U;
    uint32_t last_tick = 0U;
    uint32_t max_tick = 0U;
    double total_us = 0.0;

    for (;;) {
        int best = -1;
        for (uint16_t i = 0; i < ntrk; i++) {
            if (!tracks[i].ended) {
                if (best < 0 || tracks[i].next_tick < tracks[best].next_tick) {
                    best = (int)i;
                }
            }
        }
        if (best < 0) break;

        midi_track_cursor_t *tc = &tracks[best];
        const uint32_t tick = tc->next_tick;
        if (tick > max_tick) max_tick = tick;

        if (tc->ptr >= tc->end) {
            tc->ended = true;
            continue;
        }

        uint8_t status = *tc->ptr;
        if (status & 0x80U) {
            tc->ptr++;
            if (status < 0xF0U) {
                tc->running_status = status;
            }
        } else {
            status = tc->running_status;
        }

        if (status == 0xFFU) {
            if (tc->ptr >= tc->end) {
                tc->ended = true;
                continue;
            }
            const uint8_t mtype = *tc->ptr++;
            uint32_t mlen = 0;
            if (!read_vlq(&tc->ptr, tc->end, &mlen) ||
                (size_t)(tc->end - tc->ptr) < mlen) {
                tc->ended = true;
                continue;
            }
            if (mtype == 0x51U && mlen == 3U) {
                const uint32_t us = ((uint32_t)tc->ptr[0] << 16) |
                                    ((uint32_t)tc->ptr[1] << 8) | tc->ptr[2];
                if (us > 0U) {
                    if (tick > last_tick) {
                        total_us += ((double)(tick - last_tick) * (double)cur_tempo) / (double)ppqn;
                        last_tick = tick;
                    }
                    cur_tempo = us;
                }
            } else if (mtype == 0x2FU) {
                tc->ended = true;
                continue;
            }
            tc->ptr += mlen;
        } else if (status == 0xF0U || status == 0xF7U) {
            uint32_t slen = 0;
            if (!read_vlq(&tc->ptr, tc->end, &slen) ||
                (size_t)(tc->end - tc->ptr) < slen) {
                tc->ended = true;
                continue;
            }
            tc->ptr += slen;
        } else if (status >= 0x80U) {
            const uint8_t hi = status & 0xF0U;
            const size_t dlen = (hi == 0xC0U || hi == 0xD0U) ? 1U : 2U;
            if ((size_t)(tc->end - tc->ptr) < dlen) {
                tc->ended = true;
                continue;
            }
            tc->ptr += dlen;
        } else {
            tc->ended = true;
            continue;
        }

        prime_track_delta(tc);
    }

    if (max_tick > last_tick) {
        total_us += ((double)(max_tick - last_tick) * (double)cur_tempo) / (double)ppqn;
    }
    return (uint32_t)((total_us + 500.0) / 1000.0);
}

bool midi_synth_load(midi_synth_t *s, const uint8_t *data, size_t size, uint32_t total_ms_hint) {
    if (!s) return false;
    memset(s, 0, sizeof(*s));
    s->data = data;
    s->size = size;

    if (!parse_smf_headers(data, size, &s->ppqn, &s->track_count, s->tracks)) {
        return false;
    }

    s->total_ms = (total_ms_hint > 0U) ? total_ms_hint : midi_synth_calc_duration_ms(data, size);
    update_tempo_timing(s, 500000U);
    init_channels(s);
    s->samples_until_tick_q16 = 0U;
    return true;
}

void midi_synth_reset(midi_synth_t *s) {
    if (!s || !s->data || s->size == 0U) return;
    const uint8_t *data = s->data;
    const size_t size = s->size;
    const uint32_t total_ms = s->total_ms;
    (void)midi_synth_load(s, data, size, total_ms);
}

void midi_synth_all_notes_off(midi_synth_t *s) {
    if (!s) return;
    for (int i = 0; i < 16; i++) {
        s->channels[i].sustain = false;
    }
    for (size_t i = 0; i < MIDI_SYNTH_MAX_VOICES; i++) {
        if (s->voices[i].active) {
            s->voices[i].releasing = true;
            s->voices[i].sustained = false;
            s->voices[i].decay_mul_q15 = MIDI_FAST_REL_Q15;
        }
    }
}

static uint16_t compute_note_gain_q15(const midi_channel_state_t *cs, uint8_t vel) {
    const uint32_t vn = ((uint32_t)vel * 32767U) / 127U;
    /* Mildly compressed piano velocity curve so soft notes remain audible on handheld speaker */
    const uint32_t vcurve = (vn * (10000U + ((vn * 22767U) >> 15))) >> 15;
    const uint32_t vol = ((uint32_t)cs->volume * (uint32_t)cs->expression) / 127U;
    uint32_t g = (vcurve * vol) / 127U;
    if (g > 32767U) g = 32767U;
    return (uint16_t)g;
}

static uint32_t compute_voice_inc_q16(uint8_t note, int16_t pitch_bend) {
    uint32_t inc = g_piano_note_inc_q16[note & 0x7FU];
    if (pitch_bend == 0) return inc;
    /* Linear approximation around +-2 semitones (+-12.2%): bend in [-8192, 8191] */
    const int64_t delta = ((int64_t)inc * (int64_t)pitch_bend * 122L) / (8192LL * 1000LL);
    const int64_t adj = (int64_t)inc + delta;
    return adj > 1 ? (uint32_t)adj : 1U;
}

static int alloc_voice_slot(midi_synth_t *s) {
    int best_rel = -1;
    uint16_t best_rel_env = UINT16_MAX;
    int best_act = -1;
    uint32_t best_act_score = UINT32_MAX;

    for (int i = 0; i < (int)MIDI_SYNTH_MAX_VOICES; i++) {
        const midi_voice_t *v = &s->voices[i];
        if (!v->active) return i;
        if (v->releasing) {
            if (v->env_q15 < best_rel_env) {
                best_rel_env = v->env_q15;
                best_rel = i;
            }
        } else {
            const uint32_t score = ((uint32_t)v->env_q15 << 12) + (v->age & 0xFFFU);
            if (score < best_act_score) {
                best_act_score = score;
                best_act = i;
            }
        }
    }
    return (best_rel >= 0) ? best_rel : (best_act >= 0 ? best_act : 0);
}

static void trigger_note_on(midi_synth_t *s, uint8_t ch, uint8_t note, uint8_t vel) {
    if (note > 127U || ch == 9U) return; /* Skip percussion channel on piano-only bank */

    /* Soft-release any currently ringing instance of the same (ch, note) */
    for (size_t i = 0; i < MIDI_SYNTH_MAX_VOICES; i++) {
        midi_voice_t *v = &s->voices[i];
        if (v->active && v->ch == ch && v->note == note) {
            v->releasing = true;
            v->sustained = false;
            v->decay_mul_q15 = MIDI_FAST_REL_Q15;
        }
    }

    const int slot = alloc_voice_slot(s);
    midi_voice_t *v = &s->voices[slot];
    v->active = true;
    v->releasing = false;
    v->sustained = false;
    v->ch = ch;
    v->note = note;
    v->zone_idx = g_piano_note_zone[note];
    v->attack_step = 0U;
    v->phase_q16 = 0U;
    v->phase_inc_q16 = compute_voice_inc_q16(note, s->channels[ch].pitch_bend);
    v->env_q15 = 32767U;
    v->gain_q15 = compute_note_gain_q15(&s->channels[ch], vel);
    v->decay_mul_q15 = g_piano_note_decay_q15[note];
    v->age = ++s->voice_seq;
}

static void trigger_note_off(midi_synth_t *s, uint8_t ch, uint8_t note) {
    const bool sustain = s->channels[ch].sustain;
    for (size_t i = 0; i < MIDI_SYNTH_MAX_VOICES; i++) {
        midi_voice_t *v = &s->voices[i];
        if (v->active && v->ch == ch && v->note == note && !v->releasing) {
            if (sustain) {
                v->sustained = true;
            } else {
                v->releasing = true;
                v->decay_mul_q15 = MIDI_RELEASE_MUL_Q15;
            }
        }
    }
}

static void release_sustained_channel(midi_synth_t *s, uint8_t ch) {
    for (size_t i = 0; i < MIDI_SYNTH_MAX_VOICES; i++) {
        midi_voice_t *v = &s->voices[i];
        if (v->active && v->ch == ch && v->sustained) {
            v->sustained = false;
            v->releasing = true;
            v->decay_mul_q15 = MIDI_RELEASE_MUL_Q15;
        }
    }
}

static void handle_cc(midi_synth_t *s, uint8_t ch, uint8_t cc, uint8_t val) {
    midi_channel_state_t *cs = &s->channels[ch];
    if (cc == 7U) {
        cs->volume = val;
    } else if (cc == 11U) {
        cs->expression = val;
    } else if (cc == 64U) {
        const bool down = (val >= 64U);
        if (cs->sustain && !down) {
            release_sustained_channel(s, ch);
        }
        cs->sustain = down;
    } else if (cc == 120U || cc == 123U) {
        cs->sustain = false;
        for (size_t i = 0; i < MIDI_SYNTH_MAX_VOICES; i++) {
            midi_voice_t *v = &s->voices[i];
            if (v->active && v->ch == ch) {
                v->sustained = false;
                v->releasing = true;
                v->decay_mul_q15 = (cc == 120U) ? MIDI_FAST_REL_Q15 : MIDI_RELEASE_MUL_Q15;
            }
        }
    } else if (cc == 121U) {
        cs->volume = 100U;
        cs->expression = 127U;
        cs->pitch_bend = 0;
        if (cs->sustain) {
            cs->sustain = false;
            release_sustained_channel(s, ch);
        }
    }
}

static void process_events_at_current_tick(midi_synth_t *s) {
    for (;;) {
        int best = -1;
        for (uint16_t i = 0; i < s->track_count; i++) {
            if (!s->tracks[i].ended && s->tracks[i].next_tick <= s->cur_tick) {
                best = (int)i;
                break;
            }
        }
        if (best < 0) break;

        midi_track_cursor_t *tc = &s->tracks[best];
        if (tc->ptr >= tc->end) {
            tc->ended = true;
            continue;
        }

        uint8_t status = *tc->ptr;
        if (status & 0x80U) {
            tc->ptr++;
            if (status < 0xF0U) {
                tc->running_status = status;
            }
        } else {
            status = tc->running_status;
        }

        if (status == 0xFFU) {
            if (tc->ptr >= tc->end) {
                tc->ended = true;
                continue;
            }
            const uint8_t mtype = *tc->ptr++;
            uint32_t mlen = 0;
            if (!read_vlq(&tc->ptr, tc->end, &mlen) ||
                (size_t)(tc->end - tc->ptr) < mlen) {
                tc->ended = true;
                continue;
            }
            if (mtype == 0x51U && mlen == 3U) {
                const uint32_t us = ((uint32_t)tc->ptr[0] << 16) |
                                    ((uint32_t)tc->ptr[1] << 8) | tc->ptr[2];
                if (us > 0U) update_tempo_timing(s, us);
            } else if (mtype == 0x2FU) {
                tc->ended = true;
                continue;
            }
            tc->ptr += mlen;
        } else if (status == 0xF0U || status == 0xF7U) {
            uint32_t slen = 0;
            if (!read_vlq(&tc->ptr, tc->end, &slen) ||
                (size_t)(tc->end - tc->ptr) < slen) {
                tc->ended = true;
                continue;
            }
            tc->ptr += slen;
        } else if (status >= 0x80U) {
            const uint8_t hi = status & 0xF0U;
            const uint8_t ch = status & 0x0FU;
            const size_t dlen = (hi == 0xC0U || hi == 0xD0U) ? 1U : 2U;
            if ((size_t)(tc->end - tc->ptr) < dlen) {
                tc->ended = true;
                continue;
            }
            if (dlen == 1U) {
                tc->ptr += 1U;
            } else {
                const uint8_t d1 = tc->ptr[0];
                const uint8_t d2 = tc->ptr[1];
                tc->ptr += 2U;
                if (hi == 0x90U) {
                    if (d2 > 0U) trigger_note_on(s, ch, d1, d2);
                    else trigger_note_off(s, ch, d1);
                } else if (hi == 0x80U) {
                    trigger_note_off(s, ch, d1);
                } else if (hi == 0xB0U) {
                    handle_cc(s, ch, d1, d2);
                } else if (hi == 0xE0U) {
                    const int16_t bend = (int16_t)((((uint16_t)d2 << 7) | d1) - 8192);
                    s->channels[ch].pitch_bend = bend;
                    for (size_t v = 0; v < MIDI_SYNTH_MAX_VOICES; v++) {
                        if (s->voices[v].active && s->voices[v].ch == ch) {
                            s->voices[v].phase_inc_q16 =
                                compute_voice_inc_q16(s->voices[v].note, bend);
                        }
                    }
                }
            }
        } else {
            tc->ended = true;
            continue;
        }

        prime_track_delta(tc);
    }
}

static uint32_t next_pending_tick(const midi_synth_t *s, bool *any_active) {
    uint32_t min_t = UINT32_MAX;
    bool active = false;
    for (uint16_t i = 0; i < s->track_count; i++) {
        if (!s->tracks[i].ended) {
            active = true;
            if (s->tracks[i].next_tick < min_t) {
                min_t = s->tracks[i].next_tick;
            }
        }
    }
    *any_active = active;
    return min_t;
}

static inline int16_t soft_clip(int32_t x) {
    if (x <= 16384 && x >= -16384) return (int16_t)x;
    const int32_t sign = (x < 0) ? -1 : 1;
    const int32_t ax = (x < 0) ? -x : x;
    const int32_t over = ax - 16384;
    int32_t out = 16384 + (over >> 3);
    if (out > 22000) out = 22000;
    return (int16_t)(sign * out);
}

static void render_subblock(midi_synth_t *s, int16_t *out, size_t count) {
    int32_t mix[MIDI_SYNTH_ENV_STEP];
    for (size_t i = 0; i < count; i++) mix[i] = 0;

    for (size_t vi = 0; vi < MIDI_SYNTH_MAX_VOICES; vi++) {
        midi_voice_t *v = &s->voices[vi];
        if (!v->active) continue;

        const midi_piano_zone_t *z = &g_piano_zones[v->zone_idx];
        const int16_t *samples = z->samples;
        const uint32_t loop_start = z->loop_start;
        const uint32_t loop_end = z->loop_end;
        const uint32_t loop_len_q16 = (loop_end - loop_start) << 16;
        const uint32_t loop_end_q16 = loop_end << 16;

        uint32_t phase = v->phase_q16;
        const uint32_t inc = v->phase_inc_q16;

        /* 16-sample (~0.7 ms) linear attack ramp to eliminate attack clicks */
        const int32_t env_full = (int32_t)((((uint32_t)v->env_q15 * (uint32_t)v->gain_q15) >> 15));
        uint8_t atk = v->attack_step;

        for (size_t i = 0; i < count; i++) {
            while (phase >= loop_end_q16) {
                phase -= loop_len_q16;
            }
            const uint32_t idx = phase >> 16;
            const int32_t frac = (int32_t)(phase & 0xFFFFU);
            const int32_t s0 = samples[idx];
            const int32_t s1 = samples[idx + 1U];
            const int32_t samp = s0 + (((s1 - s0) * frac) >> 16);

            int32_t env_cur = env_full;
            if (atk < MIDI_SYNTH_ENV_STEP) {
                atk++;
                env_cur = (env_full * (int32_t)atk) / (int32_t)MIDI_SYNTH_ENV_STEP;
            }

            mix[i] += (samp * env_cur) >> 16;
            phase += inc;
        }

        v->attack_step = atk;
        v->phase_q16 = phase;
    }

    s->env_step_acc += (uint8_t)count;
    while (s->env_step_acc >= MIDI_SYNTH_ENV_STEP) {
        s->env_step_acc -= MIDI_SYNTH_ENV_STEP;
        for (size_t vi = 0; vi < MIDI_SYNTH_MAX_VOICES; vi++) {
            midi_voice_t *v = &s->voices[vi];
            if (!v->active) continue;
            v->env_q15 = (uint16_t)(((uint32_t)v->env_q15 * (uint32_t)v->decay_mul_q15) >> 15);
            if (v->env_q15 < 24U) {
                v->active = false;
            }
        }
    }

    for (size_t i = 0; i < count; i++) {
        /* 0.5x master headroom + 22k soft cap prevents speaker-amp brownout spikes */
        const int32_t scaled = mix[i] >> 1;
        out[i] = soft_clip(scaled);
    }
}

size_t midi_synth_render(midi_synth_t *s, int16_t *out_pcm, size_t frames,
                         midi_synth_status_t *status_out) {
    if (!s || !out_pcm || frames == 0U) return 0U;

    size_t done = 0U;
    int32_t peak = 0;

    while (done < frames) {
        if (!s->tracks_done) {
            while (s->samples_until_tick_q16 < 65536U && !s->tracks_done) {
                process_events_at_current_tick(s);
                bool any_active = false;
                const uint32_t next_t = next_pending_tick(s, &any_active);
                if (!any_active) {
                    s->tracks_done = true;
                    break;
                }
                const uint32_t delta_ticks = (next_t > s->cur_tick) ? (next_t - s->cur_tick) : 0U;
                s->cur_tick = next_t;
                const uint64_t add_q16 = (uint64_t)delta_ticks * (uint64_t)s->samples_per_tick_q16;
                if (add_q16 > (uint64_t)UINT32_MAX - (uint64_t)s->samples_until_tick_q16) {
                    s->samples_until_tick_q16 = UINT32_MAX;
                } else {
                    s->samples_until_tick_q16 += (uint32_t)add_q16;
                }
            }
        }

        size_t chunk = frames - done;
        if (chunk > MIDI_SYNTH_ENV_STEP) chunk = MIDI_SYNTH_ENV_STEP;
        if (!s->tracks_done) {
            const uint32_t whole = s->samples_until_tick_q16 >> 16;
            if (whole > 0U && whole < chunk) chunk = whole;
            if (whole == 0U) chunk = 1U;
        }

        render_subblock(s, out_pcm + done, chunk);

        for (size_t i = 0; i < chunk; i++) {
            int32_t v = out_pcm[done + i];
            if (v < 0) v = -v;
            if (v > peak) peak = v;
        }

        if (!s->tracks_done) {
            const uint32_t sub_q16 = (uint32_t)(chunk << 16);
            if (s->samples_until_tick_q16 >= sub_q16) {
                s->samples_until_tick_q16 -= sub_q16;
            } else {
                s->samples_until_tick_q16 = 0U;
            }
        }

        done += chunk;
        s->rendered_frames += (uint64_t)chunk;
    }

    uint8_t active_voices = 0U;
    uint32_t band_energy[MIDI_SYNTH_VIS_BANDS] = {0};
    for (size_t i = 0; i < MIDI_SYNTH_MAX_VOICES; i++) {
        const midi_voice_t *v = &s->voices[i];
        if (!v->active) continue;
        active_voices++;
        int b = ((int)v->note - 24) * (int)MIDI_SYNTH_VIS_BANDS / 84;
        if (b < 0) b = 0;
        if (b >= (int)MIDI_SYNTH_VIS_BANDS) b = (int)MIDI_SYNTH_VIS_BANDS - 1;
        const uint32_t e = ((uint32_t)v->env_q15 * (uint32_t)v->gain_q15) >> 15;
        band_energy[b] += e;
    }

    for (size_t b = 0; b < MIDI_SYNTH_VIS_BANDS; b++) {
        uint32_t tgt = (band_energy[b] * 100U) / 22000U;
        if (tgt > 100U) tgt = 100U;
        if (tgt >= s->vis_bands[b]) {
            s->vis_bands[b] = (uint8_t)tgt;
        } else {
            const uint8_t dec = (uint8_t)(s->vis_bands[b] > 8U ? s->vis_bands[b] - 8U : 0U);
            s->vis_bands[b] = (tgt > dec) ? (uint8_t)tgt : dec;
        }
    }

    if (s->tracks_done) {
        s->tail_frames += (uint32_t)done;
        if (active_voices == 0U || s->tail_frames >= MIDI_TAIL_MAX_FRAMES) {
            s->finished = true;
        }
    }

    if (status_out) {
        uint32_t pos_ms = (uint32_t)((s->rendered_frames * 1000ULL) / MIDI_SYNTH_SAMPLE_HZ);
        if (s->total_ms > 0U && pos_ms > s->total_ms) pos_ms = s->total_ms;
        uint32_t pct = (uint32_t)((peak * 100) / 32767);
        if (pct > 100U) pct = 100U;
        status_out->pos_ms = pos_ms;
        status_out->total_ms = s->total_ms;
        status_out->active_voices = active_voices;
        status_out->peak_pct = (uint8_t)pct;
        memcpy(status_out->bands, s->vis_bands, sizeof(status_out->bands));
        status_out->finished = s->finished;
    }

    return done;
}
