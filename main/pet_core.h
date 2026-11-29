#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    PET_ANIM_RELAX = 0,
    PET_ANIM_INTERACT,
    PET_ANIM_MOVE,
    PET_ANIM_SIT,
    PET_ANIM_SLEEP,
    PET_ANIM_COUNT,
} pet_anim_t;

typedef enum {
    PET_ACT_PAT = 0,
    PET_ACT_FEED,
    PET_ACT_DRINK,
    PET_ACT_PLAY,
    PET_ACT_SLEEP,
    PET_ACT_COUNT,
} pet_action_t;

typedef enum {
    PET_VOICE_NONE = 0,
    PET_VOICE_GREET,
    PET_VOICE_TAP_SHY,
    PET_VOICE_TAP_TRUST,
    PET_VOICE_MEOW,
    PET_VOICE_IDLE_HUG,
    PET_VOICE_NOTES,
    PET_VOICE_WEIRDO,
    PET_VOICE_FEED,
    PET_VOICE_DRINK,
    PET_VOICE_HUNGRY,
    PET_VOICE_THIRSTY,
    PET_VOICE_TIRED,
    PET_VOICE_SLEEPING,
    PET_VOICE_COUNT,
} pet_voice_id_t;

typedef struct {
    /* Persisted state */
    uint8_t hunger;       /* 0..100 */
    uint8_t thirst;       /* 0..100 */
    uint8_t mood;         /* 0..100 */
    uint8_t energy;       /* 0..100 */
    uint8_t trust;        /* 0..200 */
    uint8_t sleeping;     /* 0 or 1 */
    int64_t last_epoch;
    uint32_t total_pats;

    /* Transient runtime animation/dialogue state */
    pet_anim_t cur_anim;
    uint32_t anim_hold_ms;
    uint32_t auto_next_ms;
    int16_t pos_x;        /* horizontal offset inside stage (-36..+36) */
    int8_t move_dir;      /* -1 or +1 */
    bool mirror_x;
    pet_voice_id_t voice_id;
    uint32_t voice_rem_ms;
    uint32_t decay_acc_sec;
    uint32_t rng;
} pet_state_t;

void pet_core_init(pet_state_t *st, int64_t now_epoch);
void pet_core_clamp(pet_state_t *st);
void pet_core_apply_elapsed(pet_state_t *st, int64_t now_epoch);
void pet_core_tick_1s(pet_state_t *st, int64_t now_epoch);
void pet_core_tick_ms(pet_state_t *st, uint32_t dt_ms, int64_t now_epoch);
pet_voice_id_t pet_core_perform_action(pet_state_t *st, pet_action_t act, int64_t now_epoch);
pet_voice_id_t pet_core_talk(pet_state_t *st);
