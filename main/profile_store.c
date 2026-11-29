#include "profile_store.h"
#include "app_settings.h"
#include "bt_proto.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "profile_store";
static const char *PROF_NVS_NS = "profile";

static const mood_preset_t MOOD_PRESETS[MOOD_PRESET_COUNT] = {
    { 0U, 0x38BDF8U, "◆", STR_MOOD_0, STR_MOOD_TAG_0 }, /* Focused */
    { 1U, 0x4ADE80U, "●", STR_MOOD_1, STR_MOOD_TAG_1 }, /* Chill */
    { 2U, 0xFBBF24U, "★", STR_MOOD_2, STR_MOOD_TAG_2 }, /* Happy */
    { 3U, 0xA78BFAU, "♪", STR_MOOD_3, STR_MOOD_TAG_3 }, /* Creative */
    { 4U, 0xFB7185U, "▶", STR_MOOD_4, STR_MOOD_TAG_4 }, /* Gaming */
    { 5U, 0xF97316U, "•", STR_MOOD_5, STR_MOOD_TAG_5 }, /* Break */
    { 6U, 0x818CF8U, "–", STR_MOOD_6, STR_MOOD_TAG_6 }, /* Sleepy */
    { 7U, 0xEF4444U, "×", STR_MOOD_7, STR_MOOD_TAG_7 }, /* Busy */
};

static const user_profile_t DEFAULT_PROFILE = {
    .name = "Doctor",
    .title = "Rhodes Island",
    .contact = "@reliquary",
    .mood_id = 0U,
    .mood_note = "",
    .home3_style = HOME3_STYLE_SPLIT,
    .show_contact = 0U,
};

static SemaphoreHandle_t s_lock = NULL;
static user_profile_t s_prof;

static void lock_prof(void) {
    if (s_lock) (void)xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock_prof(void) {
    if (s_lock) (void)xSemaphoreGive(s_lock);
}

static void validate_profile(user_profile_t *p) {
    p->name[sizeof(p->name) - 1U] = '\0';
    p->title[sizeof(p->title) - 1U] = '\0';
    p->contact[sizeof(p->contact) - 1U] = '\0';
    p->mood_note[sizeof(p->mood_note) - 1U] = '\0';
    if (p->name[0] == '\0') {
        snprintf(p->name, sizeof(p->name), "%s", DEFAULT_PROFILE.name);
    }
    if (p->mood_id >= MOOD_PRESET_COUNT) p->mood_id = 0U;
    if (p->home3_style >= HOME3_STYLE_COUNT) p->home3_style = HOME3_STYLE_SPLIT;
    p->show_contact = p->show_contact ? 1U : 0U;
}

static void save_unlocked(void) {
    const char *part = app_settings_storage_partition();
    nvs_handle_t h;
    esp_err_t err = nvs_open_from_partition(part, PROF_NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs_open(%s/%s) failed: %s", part, PROF_NVS_NS, esp_err_to_name(err));
        return;
    }
    validate_profile(&s_prof);
    (void)nvs_set_str(h, "name", s_prof.name);
    (void)nvs_set_str(h, "title", s_prof.title);
    (void)nvs_set_str(h, "contact", s_prof.contact);
    (void)nvs_set_u8(h, "mood", s_prof.mood_id);
    (void)nvs_set_str(h, "note", s_prof.mood_note);
    (void)nvs_set_u8(h, "style", s_prof.home3_style);
    (void)nvs_set_u8(h, "showc", s_prof.show_contact);
    (void)nvs_commit(h);
    nvs_close(h);
}

void profile_store_init(void) {
    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
    }
    lock_prof();
    s_prof = DEFAULT_PROFILE;

    const char *part = app_settings_storage_partition();
    nvs_handle_t h;
    if (nvs_open_from_partition(part, PROF_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t len = sizeof(s_prof.name);
        (void)nvs_get_str(h, "name", s_prof.name, &len);
        len = sizeof(s_prof.title);
        (void)nvs_get_str(h, "title", s_prof.title, &len);
        len = sizeof(s_prof.contact);
        (void)nvs_get_str(h, "contact", s_prof.contact, &len);
        (void)nvs_get_u8(h, "mood", &s_prof.mood_id);
        len = sizeof(s_prof.mood_note);
        (void)nvs_get_str(h, "note", s_prof.mood_note, &len);
        (void)nvs_get_u8(h, "style", &s_prof.home3_style);
        (void)nvs_get_u8(h, "showc", &s_prof.show_contact);
        nvs_close(h);
    }
    validate_profile(&s_prof);
    ESP_LOGI(TAG, "Loaded profile (%s): name='%s' mood=%u style=%u",
             part, s_prof.name, (unsigned)s_prof.mood_id, (unsigned)s_prof.home3_style);
    unlock_prof();
}

void profile_store_copy(user_profile_t *out) {
    if (!out) return;
    lock_prof();
    *out = s_prof;
    unlock_prof();
}

const user_profile_t *profile_store_get(void) {
    return &s_prof;
}

void profile_store_set_mood(uint8_t mood_id) {
    lock_prof();
    s_prof.mood_id = (mood_id < MOOD_PRESET_COUNT) ? mood_id : 0U;
    unlock_prof();
}

void profile_store_set_home3_style(uint8_t style) {
    lock_prof();
    s_prof.home3_style = (style < HOME3_STYLE_COUNT) ? style : HOME3_STYLE_SPLIT;
    unlock_prof();
}

void profile_store_set_show_contact(bool show_contact) {
    lock_prof();
    s_prof.show_contact = show_contact ? 1U : 0U;
    unlock_prof();
}

void profile_store_apply_fields(uint8_t flags, const user_profile_t *src) {
    if (!src) return;
    lock_prof();
    if (flags & BT_PROF_FLAG_NAME) {
        snprintf(s_prof.name, sizeof(s_prof.name), "%s", src->name);
    }
    if (flags & BT_PROF_FLAG_TITLE) {
        snprintf(s_prof.title, sizeof(s_prof.title), "%s", src->title);
    }
    if (flags & BT_PROF_FLAG_CONTACT) {
        snprintf(s_prof.contact, sizeof(s_prof.contact), "%s", src->contact);
    }
    if (flags & BT_PROF_FLAG_MOOD) {
        s_prof.mood_id = src->mood_id;
    }
    if (flags & BT_PROF_FLAG_NOTE) {
        snprintf(s_prof.mood_note, sizeof(s_prof.mood_note), "%s", src->mood_note);
    }
    if (flags & BT_PROF_FLAG_STYLE) {
        s_prof.home3_style = src->home3_style;
    }
    if (flags & BT_PROF_FLAG_SHOW_CONTACT) {
        s_prof.show_contact = src->show_contact;
    }
    validate_profile(&s_prof);
    unlock_prof();
}

void profile_store_save(void) {
    lock_prof();
    save_unlocked();
    unlock_prof();
}

void profile_store_reset(void) {
    lock_prof();
    s_prof = DEFAULT_PROFILE;
    save_unlocked();
    unlock_prof();
}

const mood_preset_t *profile_mood_preset(uint8_t mood_id) {
    return &MOOD_PRESETS[mood_id < MOOD_PRESET_COUNT ? mood_id : 0U];
}
