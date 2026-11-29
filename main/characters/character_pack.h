#pragma once

#include "i18n.h"
#include "pet_core.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    str_id_t title_id;
    str_id_t tag_id;
    const char *body[LANG_COUNT];
} character_doc_t;

typedef struct {
    uint16_t base_hp;
    uint16_t base_atk;
    uint16_t base_def;
    uint8_t speed;
    const char *skill_name;
} character_combat_stats_t;

typedef struct {
    uint8_t numeric_id;
    const char *id;
    const char *code;
    const char *franchise;
    str_id_t name_id;
    str_id_t skin_name_id;
    str_id_t skin_series_id;
    str_id_t profile_id;
    str_id_t quote_id;
    uint8_t bday_month;
    uint8_t bday_day;
    uint32_t accent_hex;
    str_id_t pet_voices[PET_VOICE_COUNT];
    const character_doc_t *docs;
    size_t doc_count;
    character_combat_stats_t combat;
} character_pack_t;

const character_pack_t *character_active(void);
