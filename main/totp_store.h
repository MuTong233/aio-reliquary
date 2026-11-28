#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TOTP_MAX_ACCOUNTS 8U
#define TOTP_ISSUER_MAX   24U
#define TOTP_ACCOUNT_MAX  32U
#define TOTP_SECRET_MAX   40U

typedef struct {
    char issuer[TOTP_ISSUER_MAX];
    char account[TOTP_ACCOUNT_MAX];
    uint8_t secret[TOTP_SECRET_MAX];
    uint8_t secret_len;
    uint8_t digits;
    uint16_t step_sec;
} totp_account_t;

void totp_store_init(void);
size_t totp_store_count(void);
bool totp_store_is_demo(void);
uint32_t totp_store_generation(void);
bool totp_store_get(size_t idx, totp_account_t *out);
bool totp_store_upsert(const totp_account_t *acct);
bool totp_store_delete(size_t idx);
void totp_store_clear_all(void);
