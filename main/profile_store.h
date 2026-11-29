#pragma once

#include "i18n.h"
#include <stdbool.h>
#include <stdint.h>

#define MOOD_PRESET_COUNT   8U
#define HOME3_STYLE_COUNT   3U

typedef enum {
    HOME3_STYLE_SPLIT   = 0, /* Personal Card + Pet Vitals (default) */
    HOME3_STYLE_PROFILE = 1, /* Expanded Personal Card & Mood Focus */
    HOME3_STYLE_PET     = 2, /* Expanded Companion Vitals + Owner Chip */
} home3_style_t;

typedef struct {
    uint8_t id;
    uint32_t color_hex;
    const char *icon;
    str_id_t name_id;
    str_id_t tag_id;
} mood_preset_t;

typedef struct {
    char name[24];
    char title[24];
    char contact[32];
    uint8_t mood_id;      /* 0..MOOD_PRESET_COUNT-1 */
    char mood_note[32];
    uint8_t home3_style;  /* home3_style_t */
    uint8_t show_contact; /* 0 = mood note/tagline, 1 = contact handle */
} user_profile_t;

void profile_store_init(void);
void profile_store_copy(user_profile_t *out);
const user_profile_t *profile_store_get(void);
void profile_store_set_mood(uint8_t mood_id);
void profile_store_set_home3_style(uint8_t style);
void profile_store_set_show_contact(bool show_contact);
void profile_store_apply_fields(uint8_t flags, const user_profile_t *src);
void profile_store_save(void);
void profile_store_reset(void);

const mood_preset_t *profile_mood_preset(uint8_t mood_id);
