#include "adpcm.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void test_silence(void) {
    int16_t in[512];
    uint8_t enc[256];
    int16_t out[512];
    memset(in, 0, sizeof(in));

    adpcm_state_t es, ds;
    adpcm_state_init(&es);
    adpcm_state_init(&ds);

    const size_t nbytes = adpcm_encode_block(in, 512, enc, &es);
    assert(nbytes == 256U);
    adpcm_decode_block(enc, 512, out, &ds);
    assert(es.predictor == ds.predictor);
    assert(es.step_index == ds.step_index);

    for (size_t i = 0; i < 512; i++) {
        assert(out[i] >= -8 && out[i] <= 8);
    }
    printf("  silence: PASS\n");
}

static void test_sine_snr(void) {
    enum { N = 4096 };
    int16_t in[N];
    uint8_t enc[N / 2];
    int16_t out[N];

    for (int i = 0; i < N; i++) {
        const double phase = 2.0 * 3.14159265358979323846 * 440.0 * (double)i / 16000.0;
        in[i] = (int16_t)(16000.0 * sin(phase));
    }

    adpcm_state_t es, ds;
    adpcm_state_init(&es);
    adpcm_state_init(&ds);

    const size_t nbytes = adpcm_encode_block(in, N, enc, &es);
    assert(nbytes == N / 2U);
    adpcm_decode_block(enc, N, out, &ds);
    assert(es.predictor == ds.predictor);
    assert(es.step_index == ds.step_index);

    double sig_pow = 0.0;
    double err_pow = 0.0;
    for (int i = 0; i < N; i++) {
        const double s = (double)in[i];
        const double e = (double)in[i] - (double)out[i];
        sig_pow += s * s;
        err_pow += e * e;
    }
    const double snr_db = 10.0 * log10(sig_pow / (err_pow + 1.0));
    assert(snr_db > 25.0);
    printf("  sine_snr: PASS (SNR=%.2f dB)\n", snr_db);
}

static void test_extremes_and_odd_blocks(void) {
    int16_t in[17] = {
        32767, -32768, 32767, -32768, 12000, -12000, 0, 500,
        -500, 20000, 25000, 30000, -30000, -20000, 123, -456, 789
    };
    uint8_t enc1[5];
    uint8_t enc2[5];
    int16_t out[17];

    adpcm_state_t es, ds;
    adpcm_state_init(&es);
    adpcm_state_init(&ds);

    /* Split across two blocks (8 samples + 9 samples) to check odd count & state continuity */
    const size_t b1 = adpcm_encode_block(in, 8, enc1, &es);
    const adpcm_state_t mid_state = es;
    const size_t b2 = adpcm_encode_block(in + 8, 9, enc2, &es);
    assert(b1 == 4U);
    assert(b2 == 5U);

    adpcm_decode_block(enc1, 8, out, &ds);
    assert(ds.predictor == mid_state.predictor);
    assert(ds.step_index == mid_state.step_index);
    adpcm_decode_block(enc2, 9, out + 8, &ds);
    assert(ds.predictor == es.predictor);
    assert(ds.step_index == es.step_index);
    printf("  extremes_and_odd_blocks: PASS\n");
}

int main(void) {
    printf("test_adpcm:\n");
    test_silence();
    test_sine_snr();
    test_extremes_and_odd_blocks();
    printf("test_adpcm: PASS\n");
    return 0;
}
