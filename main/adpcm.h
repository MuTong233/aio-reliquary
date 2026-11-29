#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct {
    int16_t predictor;
    int8_t step_index;
} adpcm_state_t;

void adpcm_state_init(adpcm_state_t *st);
uint8_t adpcm_encode_sample(int16_t sample, adpcm_state_t *st);
int16_t adpcm_decode_sample(uint8_t nibble, adpcm_state_t *st);
size_t adpcm_encode_block(const int16_t *pcm, size_t count, uint8_t *out, adpcm_state_t *st);
void adpcm_decode_block(const uint8_t *in, size_t count, int16_t *out, adpcm_state_t *st);
