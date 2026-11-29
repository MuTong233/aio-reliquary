#pragma once

#include "bsp_button.h"
#include "i18n.h"
#include "lvgl.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *id;
    str_id_t title_id;
    str_id_t subtitle_id;
    const char *icon;
    uint32_t badge_color;
    void (*enter)(lv_obj_t *viewport);
    void (*exit)(void);
    void (*on_key)(bsp_btn_t btn, bsp_btn_ev_t ev, int mv);
    void (*on_tick)(void);
    void (*preview)(char *buf, size_t len);
    bool (*on_back)(void);
} ui_app_desc_t;

extern const ui_app_desc_t g_app_calendar;
extern const ui_app_desc_t g_app_recorder;
extern const ui_app_desc_t g_app_midi;
extern const ui_app_desc_t g_app_gallery;
extern const ui_app_desc_t g_app_stopwatch;
extern const ui_app_desc_t g_app_countdown;
extern const ui_app_desc_t g_app_dice;
extern const ui_app_desc_t g_app_pong;
extern const ui_app_desc_t g_app_totp;
extern const ui_app_desc_t g_app_pets;
extern const ui_app_desc_t g_app_showcase;
extern const ui_app_desc_t g_app_documents;
extern const ui_app_desc_t g_app_mood;
extern const ui_app_desc_t g_app_system;
extern const ui_app_desc_t g_app_settings;

void ui_home_enter(lv_obj_t *viewport);
void ui_home_exit(void);
void ui_home_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv);
void ui_home_on_tick(void);
void ui_home_refresh_theme(void);
const char *ui_home_status_label(void);

void ui_menu_enter(lv_obj_t *viewport);
void ui_menu_exit(void);
void ui_menu_on_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv);
void ui_menu_on_tick(void);
int ui_menu_app_count(void);
const ui_app_desc_t *ui_menu_get_app(int idx);

void ui_shell_init(void);
void ui_shell_handle_key(bsp_btn_t btn, bsp_btn_ev_t ev, int mv);
void ui_shell_tick_1s(void);
void ui_shell_open_menu(void);
void ui_shell_open_app(int app_idx);
void ui_shell_go_back(void);
void ui_shell_reload_view(void);
void ui_shell_set_status_title(const char *text);
void ui_shell_refresh_status(void);
void ui_shell_set_footer_hint(const char *text);
void ui_shell_set_rec_indicator(bool active);
void ui_shell_set_fullscreen(bool enabled);
bool ui_shell_is_fullscreen(void);
void ui_shell_apply_theme(void);
void ui_shell_apply_sysmon(void);

bool ui_is_audio_ready(void);
void ui_set_audio_ready(bool ready);
