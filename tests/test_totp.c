#include "totp_core.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    /* RFC 6238 Appendix B SHA-1 secret: ASCII "12345678901234567890" (20 bytes) */
    const uint8_t secret[] = "12345678901234567890";
    const size_t secret_len = sizeof(secret) - 1U;

    struct {
        uint64_t time_sec;
        uint32_t expected_8d;
    } vectors[] = {
        { 59ULL,          94287082U },
        { 1111111109ULL,   7081804U },
        { 1111111111ULL,  14050471U },
        { 1234567890ULL,  89005924U },
        { 2000000000ULL,  69279037U },
        { 20000000000ULL, 65353130U },
    };

    for (size_t i = 0; i < sizeof(vectors) / sizeof(vectors[0]); i++) {
        const uint32_t code8 = totp_generate(secret, secret_len, vectors[i].time_sec, 30U, 8U);
        if (code8 != vectors[i].expected_8d) {
            fprintf(stderr, "FAIL vector %zu: got %08u, expected %08u\n",
                    i, code8, vectors[i].expected_8d);
            return 1;
        }
        const uint32_t code6 = totp_generate(secret, secret_len, vectors[i].time_sec, 30U, 6U);
        assert(code6 == (vectors[i].expected_8d % 1000000U));
    }

    uint8_t dec[40];
    assert(totp_base32_decode("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", dec, sizeof(dec)) == 20);
    assert(memcmp(dec, "12345678901234567890", 20U) == 0);
    assert(totp_base32_decode("jbsw y3dp-ehpk3pxp====", dec, sizeof(dec)) == 10);
    assert(memcmp(dec, "\x48\x65\x6C\x6C\x6F\x21\xDE\xAD\xBE\xEF", 10U) == 0);
    assert(totp_base32_decode("INVALID*KEY", dec, sizeof(dec)) == -1);
    assert(totp_base32_decode("", dec, sizeof(dec)) == -1);

    printf("test_totp: PASS (6 RFC 6238 vectors + 6-digit truncation + Base32)\n");
    return 0;
}
