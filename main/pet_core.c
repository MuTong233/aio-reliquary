#include "pet_core.h"
#include <string.h>

#define PET_POS_LIMIT       34
#define PET_VOICE_DUR_MS    4200U
#define PET_MAX_OFFLINE_SEC (48LL * 3600LL)

static uint8_t clamp_u8(int val, int lo, int hi) {
    if (val < lo) return (uint8_t)lo;
    if (val > hi) return (uint8_t)hi;
    return (uint8_t)val;
}

static uint32_t next_rng(pet_state_t *st) {
    st->rng = st->rng * 1664525U + 1013904223U;
    return st->rng;
}

static void set_voice(pet_state_t *st, pet_voice_id_t v, uint32_t dur_ms) {
    st->voice_id = v;
    st->voice_rem_ms = dur_ms;
}

void pet_core_clamp(pet_state_t *st) {
    if (!st) return;
    st->hunger = clamp_u8(st->hunger, 0, 100);
    st->thirst = clamp_u8(st->thirst, 0, 100);
    st->mood = clamp_u8(st->mood, 0, 100);
    st->energy = clamp_u8(st->energy, 0, 100);
    st->trust = clamp_u8(st->trust, 0, 200);
    st->sleeping = st->sleeping ? 1U : 0U;
    if (st->cur_anim >= PET_ANIM_COUNT) st->cur_anim = PET_ANIM_RELAX;
    if (st->move_dir != -1 && st->move_dir != 1) st->move_dir = 1;
    if (st->rng == 0U) st->rng = 0x391A5E7BU;
}

void pet_core_init(pet_state_t *st, int64_t now_epoch) {
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->hunger = 80U;
    st->thirst = 80U;
    st->mood = 85U;
    st->energy = 85U;
    st->trust = 20U;
    st->sleeping = 0U;
    st->last_epoch = now_epoch;
    st->total_pats = 0U;
    st->cur_anim = PET_ANIM_RELAX;
    st->auto_next_ms = 4500U;
    st->pos_x = 0;
    st->move_dir = 1;
    st->mirror_x = false;
    st->rng = 0x391A5E7BU;
    set_voice(st, PET_VOICE_GREET, PET_VOICE_DUR_MS);
}

static void step_needs_minutes(pet_state_t *st, uint32_t mins) {
    if (mins == 0U) return;
    /* Gentle Tamagotchi pacing:
     * Awake: -1 hunger / 8m, -1 thirst / 6m, -1 mood / 10m, -1 energy / 8m
     * Sleeping: +2 energy / 1m, -1 hunger / 14m, -1 thirst / 12m
     * Floor at 15 offline so she never soft-locks or dies.
     */
    const int min_floor = 15;
    if (st->sleeping) {
        const int e_gain = (int)(mins * 2U);
        const int h_drop = (int)(mins / 14U);
        const int w_drop = (int)(mins / 12U);
        st->energy = clamp_u8((int)st->energy + e_gain, 0, 100);
        st->hunger = clamp_u8((int)st->hunger - h_drop, min_floor, 100);
        st->thirst = clamp_u8((int)st->thirst - w_drop, min_floor, 100);
        if (st->energy >= 98U) {
            st->sleeping = 0U;
            st->cur_anim = PET_ANIM_RELAX;
        }
    } else {
        const int h_drop = (int)(mins / 8U);
        const int w_drop = (int)(mins / 6U);
        int m_drop = (int)(mins / 10U);
        if (st->hunger < 25U || st->thirst < 25U) {
            m_drop += (int)(mins / 8U);
        }
        const int e_drop = (int)(mins / 8U);
        st->hunger = clamp_u8((int)st->hunger - h_drop, min_floor, 100);
        st->thirst = clamp_u8((int)st->thirst - w_drop, min_floor, 100);
        st->mood = clamp_u8((int)st->mood - m_drop, min_floor, 100);
        st->energy = clamp_u8((int)st->energy - e_drop, min_floor, 100);
    }
}

void pet_core_apply_elapsed(pet_state_t *st, int64_t now_epoch) {
    if (!st) return;
    pet_core_clamp(st);
    if (st->last_epoch > 0 && now_epoch > st->last_epoch) {
        int64_t dt = now_epoch - st->last_epoch;
        if (dt > PET_MAX_OFFLINE_SEC) dt = PET_MAX_OFFLINE_SEC;
        const uint32_t mins = (uint32_t)(dt / 60LL);
        step_needs_minutes(st, mins);
    }
    st->last_epoch = now_epoch;
    st->cur_anim = st->sleeping ? PET_ANIM_SLEEP : PET_ANIM_RELAX;
    st->auto_next_ms = 4000U;
    set_voice(st, st->sleeping ? PET_VOICE_SLEEPING : PET_VOICE_GREET, PET_VOICE_DUR_MS);
}

void pet_core_tick_1s(pet_state_t *st, int64_t now_epoch) {
    if (!st) return;
    st->last_epoch = now_epoch;
    st->decay_acc_sec++;
    if (st->decay_acc_sec >= 60U) {
        const uint32_t mins = st->decay_acc_sec / 60U;
        st->decay_acc_sec %= 60U;
        step_needs_minutes(st, mins);
    }
    if (!st->sleeping && st->energy < 15U) {
        st->sleeping = 1U;
        st->cur_anim = PET_ANIM_SLEEP;
        st->anim_hold_ms = 0U;
        set_voice(st, PET_VOICE_SLEEPING, PET_VOICE_DUR_MS);
    }
}

void pet_core_tick_ms(pet_state_t *st, uint32_t dt_ms, int64_t now_epoch) {
    if (!st) return;
    (void)now_epoch;

    if (st->voice_rem_ms > 0U) {
        if (dt_ms >= st->voice_rem_ms) {
            st->voice_rem_ms = 0U;
            st->voice_id = PET_VOICE_NONE;
        } else {
            st->voice_rem_ms -= dt_ms;
        }
    }

    if (st->sleeping) {
        st->cur_anim = PET_ANIM_SLEEP;
        return;
    }

    if (st->anim_hold_ms > 0U) {
        if (dt_ms >= st->anim_hold_ms) {
            st->anim_hold_ms = 0U;
            st->cur_anim = PET_ANIM_RELAX;
            st->auto_next_ms = 3500U + (next_rng(st) % 3500U);
        } else {
            st->anim_hold_ms -= dt_ms;
        }
    }

    if (st->cur_anim == PET_ANIM_MOVE) {
        const int16_t step = (int16_t)((dt_ms + 30U) / 60U);
        st->pos_x = (int16_t)(st->pos_x + st->move_dir * (step > 0 ? step : 1));
        if (st->pos_x >= PET_POS_LIMIT) {
            st->pos_x = PET_POS_LIMIT;
            st->move_dir = -1;
        } else if (st->pos_x <= -PET_POS_LIMIT) {
            st->pos_x = -PET_POS_LIMIT;
            st->move_dir = 1;
        }
        /* Spine default faces right; mirror horizontally when moving left */
        st->mirror_x = (st->move_dir < 0);
    }

    if (st->anim_hold_ms == 0U) {
        if (dt_ms >= st->auto_next_ms) {
            const uint32_t r = next_rng(st) % 100U;
            if (st->energy < 25U) {
                st->cur_anim = (r < 65U) ? PET_ANIM_SIT : PET_ANIM_RELAX;
            } else if (r < 45U) {
                st->cur_anim = PET_ANIM_RELAX;
            } else if (r < 75U) {
                st->cur_anim = PET_ANIM_MOVE;
                if ((next_rng(st) & 1U) == 0U) st->move_dir = -st->move_dir;
                st->mirror_x = (st->move_dir < 0);
            } else {
                st->cur_anim = PET_ANIM_SIT;
            }
            st->auto_next_ms = 3800U + (next_rng(st) % 4200U);

            if (st->voice_id == PET_VOICE_NONE && (next_rng(st) % 5U) == 0U) {
                if (st->hunger < 35U) set_voice(st, PET_VOICE_HUNGRY, PET_VOICE_DUR_MS);
                else if (st->thirst < 35U) set_voice(st, PET_VOICE_THIRSTY, PET_VOICE_DUR_MS);
                else if (st->energy < 30U) set_voice(st, PET_VOICE_TIRED, PET_VOICE_DUR_MS);
            }
        } else {
            st->auto_next_ms -= dt_ms;
        }
    }
}

pet_voice_id_t pet_core_perform_action(pet_state_t *st, pet_action_t act, int64_t now_epoch) {
    if (!st) return PET_VOICE_NONE;
    st->last_epoch = now_epoch;

    switch (act) {
    case PET_ACT_PAT:
        st->total_pats++;
        st->mood = clamp_u8((int)st->mood + 12, 0, 100);
        st->trust = clamp_u8((int)st->trust + 2, 0, 200);
        if (st->sleeping) {
            st->cur_anim = PET_ANIM_SLEEP;
            set_voice(st, PET_VOICE_IDLE_HUG, PET_VOICE_DUR_MS);
        } else {
            st->cur_anim = PET_ANIM_INTERACT;
            st->anim_hold_ms = 2200U;
            if (st->trust < 40U) {
                set_voice(st, PET_VOICE_TAP_SHY, PET_VOICE_DUR_MS);
            } else {
                set_voice(st, (st->total_pats & 1U) ? PET_VOICE_TAP_TRUST : PET_VOICE_MEOW,
                          PET_VOICE_DUR_MS);
            }
        }
        break;

    case PET_ACT_FEED:
        st->sleeping = 0U;
        st->hunger = clamp_u8((int)st->hunger + 28, 0, 100);
        st->thirst = clamp_u8((int)st->thirst - 4, 0, 100);
        st->mood = clamp_u8((int)st->mood + 6, 0, 100);
        st->trust = clamp_u8((int)st->trust + 2, 0, 200);
        st->cur_anim = PET_ANIM_INTERACT;
        st->anim_hold_ms = 2200U;
        set_voice(st, PET_VOICE_FEED, PET_VOICE_DUR_MS);
        break;

    case PET_ACT_DRINK:
        st->sleeping = 0U;
        st->thirst = clamp_u8((int)st->thirst + 32, 0, 100);
        st->mood = clamp_u8((int)st->mood + 5, 0, 100);
        st->trust = clamp_u8((int)st->trust + 1, 0, 200);
        st->cur_anim = PET_ANIM_INTERACT;
        st->anim_hold_ms = 2200U;
        set_voice(st, PET_VOICE_DRINK, PET_VOICE_DUR_MS);
        break;

    case PET_ACT_PLAY:
        if (st->energy < 15U) {
            st->sleeping = 0U;
            st->cur_anim = PET_ANIM_SIT;
            st->anim_hold_ms = 2500U;
            set_voice(st, PET_VOICE_TIRED, PET_VOICE_DUR_MS);
        } else {
            st->sleeping = 0U;
            st->mood = clamp_u8((int)st->mood + 18, 0, 100);
            st->energy = clamp_u8((int)st->energy - 10, 0, 100);
            st->thirst = clamp_u8((int)st->thirst - 6, 0, 100);
            st->hunger = clamp_u8((int)st->hunger - 5, 0, 100);
            st->trust = clamp_u8((int)st->trust + 3, 0, 200);
            st->cur_anim = PET_ANIM_MOVE;
            st->anim_hold_ms = 4200U;
            set_voice(st, (next_rng(st) & 1U) ? PET_VOICE_NOTES : PET_VOICE_MEOW,
                      PET_VOICE_DUR_MS);
        }
        break;

    case PET_ACT_SLEEP:
        st->sleeping = st->sleeping ? 0U : 1U;
        st->anim_hold_ms = 0U;
        if (st->sleeping) {
            st->cur_anim = PET_ANIM_SLEEP;
            set_voice(st, PET_VOICE_SLEEPING, PET_VOICE_DUR_MS);
        } else {
            st->cur_anim = PET_ANIM_RELAX;
            st->auto_next_ms = 4000U;
            set_voice(st, PET_VOICE_GREET, PET_VOICE_DUR_MS);
        }
        break;

    default:
        break;
    }
    return st->voice_id;
}

pet_voice_id_t pet_core_talk(pet_state_t *st) {
    if (!st) return PET_VOICE_NONE;
    static const pet_voice_id_t POOL[5] = {
        PET_VOICE_GREET,
        PET_VOICE_IDLE_HUG,
        PET_VOICE_NOTES,
        PET_VOICE_WEIRDO,
        PET_VOICE_MEOW,
    };
    const uint32_t idx = (st->total_pats + (next_rng(st) % 5U)) % 5U;
    st->total_pats++;
    st->mood = clamp_u8((int)st->mood + 4, 0, 100);
    st->trust = clamp_u8((int)st->trust + 1, 0, 200);
    if (!st->sleeping) {
        st->cur_anim = PET_ANIM_INTERACT;
        st->anim_hold_ms = 2200U;
    }
    set_voice(st, POOL[idx], PET_VOICE_DUR_MS + 800U);
    return st->voice_id;
}
