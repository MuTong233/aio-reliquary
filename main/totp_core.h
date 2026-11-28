#pragma once

#include <stddef.h>
#include <stdint.h>

void totp_sha1(const uint8_t *data, size_t len, uint8_t out[20]);
void totp_hmac_sha1(const uint8_t *key, size_t key_len,
                    const uint8_t *msg, size_t msg_len, uint8_t out[20]);
uint32_t totp_generate(const uint8_t *key, size_t key_len,
                       uint64_t unix_sec, uint32_t step_sec, uint8_t digits);

/**
 * Decode an RFC 4648 Base32 secret string (case-insensitive, ignores spaces, '-' and '=').
 * Returns decoded byte count (1..max_out), or -1 on invalid input / buffer overflow.
 */
int totp_base32_decode(const char *in, uint8_t *out, size_t max_out);
