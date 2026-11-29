#include "adpcm.h"

static const int8_t IMA_INDEX_TABLE[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8,
};

static const int16_t IMA_STEP_TABLE[89] = {
       7,     8,     9,    10,    11,    12,    13,    14,    16,    17,
      19,    21,    23,    25,    28,    31,    34,    37,    41,    45,
      50,    55,    60,    66,    73,    80,    88,    97,   107,   118,
     130,   143,   157,   173,   190,   209,   230,   253,   279,   307,
     337,   371,   408,   449,   494,   544,   598,   658,   724,   796,
     876,   963,  1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,
    5894,  6484,  7132,  7845,  8630,  9493, 10442, 11487, 12635, 13899,
   15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
};

static int8_t clamp_step_index(int idx) {
    if (idx < 0) return 0;
    if (idx > 88) return 88;
    return (int8_t)idx;
}

static int16_t clamp_i16(int32_t v) {
    if (v > 32767) return 32767;
    if (v < -32768) return -32768;
    return (int16_t)v;
}

void adpcm_state_init(adpcm_state_t *st) {
    if (!st) return;
    st->predictor = 0;
    st->step_index = 0;
}

uint8_t adpcm_encode_sample(int16_t sample, adpcm_state_t *st) {
    const int8_t idx = clamp_step_index(st->step_index);
    const int32_t step = IMA_STEP_TABLE[idx];
    int32_t diff = (int32_t)sample - (int32_t)st->predictor;
    uint8_t nibble = 0U;

    if (diff < 0) {
        nibble = 8U;
        diff = -diff;
    }

    int32_t delta = step >> 3;
    if (diff >= step) {
        nibble |= 4U;
        diff -= step;
        delta += step;
    }
    if (diff >= (step >> 1)) {
        nibble |= 2U;
        diff -= (step >> 1);
        delta += (step >> 1);
    }
    if (diff >= (step >> 2)) {
        nibble |= 1U;
        delta += (step >> 2);
    }

    int32_t pred = (int32_t)st->predictor + ((nibble & 8U) ? -delta : delta);
    st->predictor = clamp_i16(pred);
    st->step_index = clamp_step_index((int)idx + IMA_INDEX_TABLE[nibble]);
    return nibble;
}

int16_t adpcm_decode_sample(uint8_t nibble, adpcm_state_t *st) {
    nibble &= 0x0FU;
    const int8_t idx = clamp_step_index(st->step_index);
    const int32_t step = IMA_STEP_TABLE[idx];

    int32_t delta = step >> 3;
    if (nibble & 4U) delta += step;
    if (nibble & 2U) delta += (step >> 1);
    if (nibble & 1U) delta += (step >> 2);

    int32_t pred = (int32_t)st->predictor + ((nibble & 8U) ? -delta : delta);
    st->predictor = clamp_i16(pred);
    st->step_index = clamp_step_index((int)idx + IMA_INDEX_TABLE[nibble]);
    return st->predictor;
}

size_t adpcm_encode_block(const int16_t *pcm, size_t count, uint8_t *out, adpcm_state_t *st) {
    if (!pcm || !out || !st || count == 0U) return 0U;
    size_t out_bytes = 0U;
    for (size_t i = 0; i < count; i += 2U) {
        const uint8_t lo = adpcm_encode_sample(pcm[i], st);
        const uint8_t hi = (i + 1U < count) ? adpcm_encode_sample(pcm[i + 1U], st) : 0U;
        out[out_bytes++] = (uint8_t)((hi << 4) | (lo & 0x0FU));
    }
    return out_bytes;
}

void adpcm_decode_block(const uint8_t *in, size_t count, int16_t *out, adpcm_state_t *st) {
    if (!in || !out || !st || count == 0U) return;
    size_t in_idx = 0U;
    for (size_t i = 0; i < count; i += 2U) {
        const uint8_t b = in[in_idx++];
        out[i] = adpcm_decode_sample(b & 0x0FU, st);
        if (i + 1U < count) {
            out[i + 1U] = adpcm_decode_sample((uint8_t)(b >> 4), st);
        }
    }
}
