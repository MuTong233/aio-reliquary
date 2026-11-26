#pragma once

#include <stddef.h>
#include <stdint.h>

void totp_sha1(const uint8_t *data, size_t len, uint8_t out[20]);
void totp_hmac_sha1(const uint8_t *key, size_t key_len,
                    const uint8_t *msg, size_t msg_len, uint8_t out[20]);
uint32_t totp_generate(const uint8_t *key, size_t key_len,
                       uint64_t unix_sec, uint32_t step_sec, uint8_t digits);
