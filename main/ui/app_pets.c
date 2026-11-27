#include "ui_app.h"
#include "ui_theme.h"
#include "app_settings.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "i18n.h"
#include "pet_core.h"
#include "pet_rosmon_sprites.h"
#include "pet_sprite_dec.h"
#include "pet_storage.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *TAG = "app_pets";

#define PET_CANVAS_BYTES  (PET_SPRITE_W * PET_SPRITE_H * sizeof(uint16_t))
#define PET_TICK_MS       80U
#define PET_BAR_W         45

static int s_sel_act = 0;
static uint16_t *s_canvas_buf = NULL;
static uint32_t s_anim_elapsed_ms = 0U;
static uint8_t s_frame_idx = 0U;
static pet_anim_t s_last_anim = PET_ANIM_COUNT;
static uint8_t s_last_drawn_frame = 255U;
static bool s_last_mirror = false;
static uint16_t s_last_bg565 = 0U;
static pet_voice_id_t s_last_voice = PET_VOICE_NONE;
static int16_t s_last_pos_x = 999;

static lv_obj_t *s_trust_lbl = NULL;
static lv_obj_t *s_bar_fills[4];
static lv_obj_t *s_canvas = NULL;
static lv_obj_t *s_bubble = NULL;
static lv_obj_t *s_bubble_lbl = NULL;
static lv_obj_t *s_state_tag = NULL;
static lv_obj_t *s_zzz_lbl = NULL;
static lv_obj_t *s_stat_focus_lbl = NULL;
static lv_obj_t *s_stat_all_lbl = NULL;
static lv_obj_t *s_pills[PET_ACT_COUNT];
static lv_obj_t *s_pill_lbls[PET_ACT_COUNT];
static lv_timer_t *s_timer = NULL;

static int64_t now_epoch_sec(void) {
    const time_t now = time(NULL);
    return (now > 0) ? (int64_t)now : 0LL;
}

static const char *voice_str(pet_voice_id_t id) {
    switch (id) {
    case PET_VOICE_GREET:     return i18n_str(STR_PET_V_GREET);
    case PET_VOICE_TAP_SHY:   return i18n_str(STR_PET_V_TAP_SHY);
    case PET_VOICE_TAP_TRUST: return i18n_str(STR_PET_V_TAP_TRUST);
    case PET_VOICE_MEOW:      return i18n_str(STR_PET_V_MEOW);
    case PET_VOICE_IDLE_HUG:  return i18n_str(STR_PET_V_IDLE_HUG);
    case PET_VOICE_NOTES:     return i18n_str(STR_PET_V_NOTES);
    case PET_VOICE_WEIRDO:    return i18n_str(STR_PET_V_WEIRDO);
    case PET_VOICE_FEED:      return i18n_str(STR_PET_V_FEED);
    case PET_VOICE_DRINK:     return i18n_str(STR_PET_V_DRINK);
    case PET_VOICE_HUNGRY:    return i18n_str(STR_PET_V_HUNGRY);
    case PET_VOICE_THIRSTY:   return i18n_str(STR_PET_V_THIRSTY);
    case PET_VOICE_TIRED:     return i18n_str(STR_PET_V_TIRED);
    case PET_VOICE_SLEEPING:  return i18n_str(STR_PET_V_SLEEPING);
    default:                  return "";
    }
}

static const char *anim_name_str(pet_anim_t a) {
    static const str_id_t ids[PET_ANIM_COUNT] = {
        STR_PETS_RELAX,
        STR_PETS_INTERACT,
        STR_PETS_MOVE,
        STR_PETS_SIT,
        STR_PETS_SLEEP,
    };
    return i18n_str(ids[a < PET_ANIM_COUNT ? a : 0]);
}

static lv_color_t need_bar_color(uint8_t val, lv_color_t normal_col) {
    if (val < 20U) return ui_red_color();
    if (val < 40U) return ui_amber_color();
    return normal_col;
}

static uint16_t card_bg_rgb565(void) {
    const uint32_t hex = ui_is_dark() ? 0x131A28U : 0xFFFFFFU;
    return pet_rgb888_to_565((uint8_t)((hex >> 16) & 0xFFU),
                             (uint8_t)((hex >> 8) & 0xFFU),
                             (uint8_t)(hex & 0xFFU));
}

static void viewport_delete_cb(lv_event_t *e) {
    void *buf = lv_event_get_user_data(e);
    if (buf) free(buf);
}

static void refresh_vitals_and_pills(void) {
    const pet_state_t *st = pet_storage_state();
    const lv_color_t accent = ui_accent_color();

    if (s_trust_lbl) {
        const unsigned trust_pct = (unsigned)((st->trust * 100U) / 200U);
        lv_label_set_text_fmt(s_trust_lbl, "★ %u%%", trust_pct);
        lv_obj_set_style_text_color(s_trust_lbl, accent, 0);
    }

    const uint8_t vals[4] = { st->hunger, st->thirst, st->mood, st->energy };
    const lv_color_t cols[4] = {
        ui_green_color(),
        ui_blue_color(),
        lv_color_hex(0xF472B6),
        accent,
    };
    for (int i = 0; i < 4; i++) {
        if (!s_bar_fills[i]) continue;
        int32_t w = ((int32_t)vals[i] * PET_BAR_W) / 100;
        if (w < 2 && vals[i] > 0U) w = 2;
        lv_obj_set_width(s_bar_fills[i], w);
        lv_obj_set_style_bg_color(s_bar_fills[i], need_bar_color(vals[i], cols[i]), 0);
    }

    if (s_stat_focus_lbl) {
        str_id_t lbl_id = STR_PET_LBL_M;
        uint8_t focus_val = st->mood;
        if (s_sel_act == PET_ACT_FEED) {
            lbl_id = STR_PET_LBL_H;
            focus_val = st->hunger;
        } else if (s_sel_act == PET_ACT_DRINK) {
            lbl_id = STR_PET_LBL_W;
            focus_val = st->thirst;
        } else if (s_sel_act == PET_ACT_SLEEP) {
            lbl_id = STR_PET_LBL_E;
            focus_val = st->energy;
        }
        lv_label_set_text_fmt(s_stat_focus_lbl, "%s %u%%",
                              i18n_str(lbl_id), (unsigned)focus_val);
        lv_obj_set_style_text_color(s_stat_focus_lbl, accent, 0);
    }

    if (s_stat_all_lbl) {
        lv_label_set_text_fmt(s_stat_all_lbl, "%u/%u/%u/%u",
                              (unsigned)st->hunger, (unsigned)st->thirst,
                              (unsigned)st->mood, (unsigned)st->energy);
    }

    const char *act_names[PET_ACT_COUNT] = {
        i18n_str(STR_PET_ACT_PAT),
        i18n_str(STR_PET_ACT_FEED),
        i18n_str(STR_PET_ACT_DRINK),
        i18n_str(STR_PET_ACT_PLAY),
        i18n_str(st->sleeping ? STR_PET_ACT_WAKE : STR_PET_ACT_SLEEP),
    };
    for (int i = 0; i < PET_ACT_COUNT; i++) {
        if (!s_pills[i]) continue;
        const bool sel = (i == s_sel_act);
        lv_obj_set_style_bg_color(s_pills[i], sel ? ui_card_sel_color() : ui_card_color(), 0);
        lv_obj_set_style_border_color(s_pills[i], sel ? accent : ui_border_color(), 0);
        if (s_pill_lbls[i]) {
            lv_label_set_text(s_pill_lbls[i], act_names[i]);
            lv_obj_set_style_text_color(
                s_pill_lbls[i],
                sel ? accent : ui_text_body_color(), 0);
        }
    }
}

static void refresh_stage(bool force_redraw) {
    pet_state_t *st = pet_storage_state();
    const pet_anim_t anim = st->cur_anim < PET_ANIM_COUNT ? st->cur_anim : PET_ANIM_RELAX;

    if (anim != s_last_anim) {
        s_last_anim = anim;
        s_frame_idx = 0U;
        s_anim_elapsed_ms = 0U;
        if (s_state_tag) {
            lv_label_set_text(s_state_tag, anim_name_str(anim));
        }
    }

    if (s_zzz_lbl) {
        lv_obj_set_hidden(s_zzz_lbl, !st->sleeping);
    }

    if (st->voice_id != s_last_voice) {
        s_last_voice = st->voice_id;
        if (s_bubble && s_bubble_lbl) {
            if (st->voice_id == PET_VOICE_NONE) {
                lv_obj_set_hidden(s_bubble, true);
            } else {
                lv_label_set_text(s_bubble_lbl, voice_str(st->voice_id));
                lv_obj_set_hidden(s_bubble, false);
            }
        }
    }

    if (s_canvas && st->pos_x != s_last_pos_x) {
        s_last_pos_x = st->pos_x;
        lv_obj_align(s_canvas, LV_ALIGN_BOTTOM_MID, st->pos_x, -2);
    }

    const uint16_t bg565 = card_bg_rgb565();
    if (s_canvas && s_canvas_buf &&
        (force_redraw ||
         s_frame_idx != s_last_drawn_frame ||
         st->mirror_x != s_last_mirror ||
         bg565 != s_last_bg565)) {
        const uint8_t shadow_y = (anim == PET_ANIM_SIT || anim == PET_ANIM_SLEEP) ? 84U : 77U;
        if (pet_sprite_decode_rgb565(&g_pet_rosmon_sheet, (uint8_t)anim, s_frame_idx,
                                     bg565, st->mirror_x, shadow_y, s_canvas_buf)) {
            lv_obj_invalidate(s_canvas);
            s_last_drawn_frame = s_frame_idx;
            s_last_mirror = st->mirror_x;
            s_last_bg565 = bg565;
        }
    }
}

static void pets_timer_cb(lv_timer_t *timer) {
    (void)timer;
    pet_state_t *st = pet_storage_state();
    const pet_anim_t prev_anim = st->cur_anim;
    pet_core_tick_ms(st, PET_TICK_MS, now_epoch_sec());

    if (st->cur_anim != prev_anim) {
        s_frame_idx = 0U;
        s_anim_elapsed_ms = 0U;
    } else {
        const pet_sprite_anim_t *ad = &g_pet_rosmon_sheet.anims[st->cur_anim];
        s_anim_elapsed_ms += PET_TICK_MS;
        if (ad->frame_ms > 0U && s_anim_elapsed_ms >= ad->frame_ms) {
            s_anim_elapsed_ms %= ad->frame_ms;
            s_frame_idx = (uint8_t)((s_frame_idx + 1U) % ad->frame_count);
        }
    }

    refresh_stage(false);
}

static void pets_enter(lv_obj_t *viewport) {
    const lv_color_t accent = ui_accent_color();
    s_sel_act = 0;
    s_anim_elapsed_ms = 0U;
    s_frame_idx = 0U;
    s_last_anim = PET_ANIM_COUNT;
    s_last_drawn_frame = 255U;
    s_last_voice = (pet_voice_id_t)255;
    s_last_pos_x = 999;

    s_canvas_buf = malloc(PET_CANVAS_BYTES);
    if (!s_canvas_buf) {
        ESP_LOGE(TAG, "Failed to allocate %u B canvas buffer", (unsigned)PET_CANVAS_BYTES);
        return;
    }
    lv_obj_add_event_cb(viewport, viewport_delete_cb, LV_EVENT_DELETE, s_canvas_buf);

    /* Top Vitals Card (206x38) */
    lv_obj_t *hdr = ui_create_card(viewport, 206, 38, 10, 6);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 4);

    lv_obj_t *name_lbl = lv_label_create(hdr);
    lv_label_set_text(name_lbl, i18n_str(STR_PET_ROSMON));
    lv_obj_set_style_text_font(name_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(name_lbl, ui_text_color(), 0);
    lv_obj_align(name_lbl, LV_ALIGN_TOP_LEFT, 2, -2);

    s_trust_lbl = lv_label_create(hdr);
    lv_obj_set_style_text_font(s_trust_lbl, &font_sarasa_14, 0);
    lv_obj_align(s_trust_lbl, LV_ALIGN_TOP_RIGHT, -2, -2);

    for (int i = 0; i < 4; i++) {
        lv_obj_t *trk = lv_obj_create(hdr);
        lv_obj_remove_style_all(trk);
        lv_obj_set_size(trk, PET_BAR_W, 5);
        lv_obj_set_style_radius(trk, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(trk, ui_track_color(), 0);
        lv_obj_set_style_bg_opa(trk, LV_OPA_COVER, 0);
        lv_obj_align(trk, LV_ALIGN_BOTTOM_LEFT, 1 + i * 49, -1);
        lv_obj_set_scrollable(trk, false);

        lv_obj_t *fill = lv_obj_create(trk);
        lv_obj_remove_style_all(fill);
        lv_obj_set_size(fill, PET_BAR_W, 5);
        lv_obj_set_style_radius(fill, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(fill, LV_OPA_COVER, 0);
        lv_obj_set_pos(fill, 0, 0);
        s_bar_fills[i] = fill;
    }

    /* Center Chibi Stage Card (206x138) */
    lv_obj_t *stage = ui_create_card(viewport, 206, 138, 14, 4);
    lv_obj_align(stage, LV_ALIGN_TOP_MID, 0, 46);

    s_canvas = lv_canvas_create(stage);
    lv_canvas_set_buffer(s_canvas, s_canvas_buf, PET_SPRITE_W, PET_SPRITE_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_align(s_canvas, LV_ALIGN_BOTTOM_MID, 0, -2);

    s_state_tag = lv_label_create(stage);
    lv_obj_set_style_text_font(s_state_tag, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_state_tag, ui_text_dim_color(), 0);
    lv_obj_align(s_state_tag, LV_ALIGN_TOP_RIGHT, -4, 0);

    s_zzz_lbl = lv_label_create(stage);
    lv_label_set_text(s_zzz_lbl, "Zzz");
    lv_obj_set_style_text_font(s_zzz_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_zzz_lbl, accent, 0);
    lv_obj_align(s_zzz_lbl, LV_ALIGN_TOP_LEFT, 4, 0);
    lv_obj_set_hidden(s_zzz_lbl, true);

    s_bubble = lv_obj_create(stage);
    lv_obj_remove_style_all(s_bubble);
    lv_obj_set_size(s_bubble, 192, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(s_bubble, 9, 0);
    lv_obj_set_style_bg_color(s_bubble, ui_card_sel_color(), 0);
    lv_obj_set_style_bg_opa(s_bubble, LV_OPA_90, 0);
    lv_obj_set_style_border_width(s_bubble, 1, 0);
    lv_obj_set_style_border_color(s_bubble, accent, 0);
    lv_obj_set_style_pad_hor(s_bubble, 7, 0);
    lv_obj_set_style_pad_ver(s_bubble, 3, 0);
    lv_obj_align(s_bubble, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_scrollable(s_bubble, false);
    lv_obj_set_hidden(s_bubble, true);

    s_bubble_lbl = lv_label_create(s_bubble);
    lv_obj_set_width(s_bubble_lbl, 176);
    lv_label_set_long_mode(s_bubble_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_bubble_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_bubble_lbl, ui_text_color(), 0);
    lv_obj_center(s_bubble_lbl);

    /* Bottom Stats Readout & 5 Action Pills */
    s_stat_focus_lbl = lv_label_create(viewport);
    lv_obj_set_style_text_font(s_stat_focus_lbl, &font_sarasa_14, 0);
    lv_obj_set_pos(s_stat_focus_lbl, 19, 187);

    s_stat_all_lbl = lv_label_create(viewport);
    lv_obj_set_style_text_font(s_stat_all_lbl, &font_sarasa_14, 0);
    lv_obj_set_style_text_color(s_stat_all_lbl, ui_text_dim_color(), 0);
    lv_obj_align(s_stat_all_lbl, LV_ALIGN_TOP_RIGHT, -19, 187);

    for (int i = 0; i < PET_ACT_COUNT; i++) {
        lv_obj_t *pill = ui_create_card(viewport, 38, 36, 9, 0);
        lv_obj_set_pos(pill, 17 + i * 42, 206);
        lv_obj_t *lbl = lv_label_create(pill);
        lv_obj_set_style_text_font(lbl, &font_sarasa_14, 0);
        lv_obj_center(lbl);
        s_pills[i] = pill;
        s_pill_lbls[i] = lbl;
    }

    refresh_vitals_and_pills();
    refresh_stage(true);
    s_timer = lv_timer_create(pets_timer_cb, PET_TICK_MS, NULL);
    ui_shell_set_footer_hint(i18n_str(STR_HINT_PETS));
}

static void pets_exit(void) {
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    pet_storage_save();
    s_canvas_buf = NULL; /* Freed by LV_EVENT_DELETE on viewport */
    s_trust_lbl = NULL;
    for (int i = 0; i < 4; i++) s_bar_fills[i] = NULL;
    s_canvas = NULL;
    s_bubble = NULL;
    s_bubble_lbl = NULL;
    s_state_tag = NULL;
    s_zzz_lbl = NULL;
    s_stat_focus_lbl = NULL;
    s_stat_all_lbl = NULL;
    for (int i = 0; i < PET_ACT_COUNT; i++) {
        s_pills[i] = NULL;
        s_pill_lbls[i] = NULL;
    }
}

static void pets_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv) {
    (void)mv;
    pet_state_t *st = pet_storage_state();

    if (ev == BSP_BTN_DOUBLE && btn == BSP_BTN_OK) {
        (void)pet_core_talk(st);
        pet_storage_save();
        s_frame_idx = 0U;
        s_anim_elapsed_ms = 0U;
        refresh_vitals_and_pills();
        refresh_stage(true);
        return;
    }

    if (ev != BSP_BTN_CLICK) return;

    if (btn == BSP_BTN_UP) {
        s_sel_act = (s_sel_act - 1 + PET_ACT_COUNT) % PET_ACT_COUNT;
        refresh_vitals_and_pills();
    } else if (btn == BSP_BTN_DOWN) {
        s_sel_act = (s_sel_act + 1) % PET_ACT_COUNT;
        refresh_vitals_and_pills();
    } else if (btn == BSP_BTN_OK) {
        (void)pet_core_perform_action(st, (pet_action_t)s_sel_act, now_epoch_sec());
        pet_storage_save();
        s_frame_idx = 0U;
        s_anim_elapsed_ms = 0U;
        refresh_vitals_and_pills();
        refresh_stage(true);
    }
}

static void pets_on_tick(void) {
    refresh_vitals_and_pills();
}

static void pets_preview(char *buf, size_t len) {
    const pet_state_t *st = pet_storage_state();
    snprintf(buf, len, "%s · ★%u%%",
             i18n_str(STR_PET_ROSMON), (unsigned)((st->trust * 100U) / 200U));
}

const ui_app_desc_t g_app_pets = {
    .id = "pets",
    .title_id = STR_APP_PETS,
    .subtitle_id = STR_SUB_PETS,
    .icon = LV_SYMBOL_HOME,
    .badge_color = 0xF472B6,
    .enter = pets_enter,
    .exit = pets_exit,
    .on_key = pets_on_key,
    .on_tick = pets_on_tick,
    .preview = pets_preview,
};
