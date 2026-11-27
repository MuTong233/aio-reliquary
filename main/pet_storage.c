#include "pet_storage.h"
#include "app_settings.h"
#include "esp_log.h"
#include "nvs.h"
#include <time.h>

static const char *TAG = "pet_store";
static const char *PET_NVS_NS = "pet";

#define PET_SAVE_PERIOD_SEC 300U

static pet_state_t s_pet;
static uint32_t s_save_ticks = 0U;

static int64_t current_epoch(void) {
    const time_t now = time(NULL);
    return (now > 0) ? (int64_t)now : 0LL;
}

void pet_storage_init_and_load(void) {
    const int64_t now = current_epoch();
    pet_core_init(&s_pet, now);

    const char *part = app_settings_storage_partition();
    nvs_handle_t h;
    if (nvs_open_from_partition(part, PET_NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "No saved pet state in %s yet, starting fresh", part);
        return;
    }

    uint8_t u8v = 0;
    uint32_t u32v = 0;
    int64_t i64v = 0;
    if (nvs_get_u8(h, "hunger", &u8v) == ESP_OK) s_pet.hunger = u8v;
    if (nvs_get_u8(h, "thirst", &u8v) == ESP_OK) s_pet.thirst = u8v;
    if (nvs_get_u8(h, "mood", &u8v) == ESP_OK) s_pet.mood = u8v;
    if (nvs_get_u8(h, "energy", &u8v) == ESP_OK) s_pet.energy = u8v;
    if (nvs_get_u8(h, "trust", &u8v) == ESP_OK) s_pet.trust = u8v;
    if (nvs_get_u8(h, "sleep", &u8v) == ESP_OK) s_pet.sleeping = u8v;
    if (nvs_get_i64(h, "epoch", &i64v) == ESP_OK) s_pet.last_epoch = i64v;
    if (nvs_get_u32(h, "pats", &u32v) == ESP_OK) s_pet.total_pats = u32v;
    nvs_close(h);

    pet_core_apply_elapsed(&s_pet, now);
    ESP_LOGI(TAG, "Loaded pet (%s): H=%u W=%u M=%u E=%u T=%u sleep=%u",
             part, s_pet.hunger, s_pet.thirst, s_pet.mood,
             s_pet.energy, s_pet.trust, s_pet.sleeping);
}

pet_state_t *pet_storage_state(void) {
    return &s_pet;
}

void pet_storage_save(void) {
    const char *part = app_settings_storage_partition();
    nvs_handle_t h;
    esp_err_t err = nvs_open_from_partition(part, PET_NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "pet save open(%s) failed: %s", part, esp_err_to_name(err));
        return;
    }
    nvs_set_u8(h, "hunger", s_pet.hunger);
    nvs_set_u8(h, "thirst", s_pet.thirst);
    nvs_set_u8(h, "mood", s_pet.mood);
    nvs_set_u8(h, "energy", s_pet.energy);
    nvs_set_u8(h, "trust", s_pet.trust);
    nvs_set_u8(h, "sleep", s_pet.sleeping);
    nvs_set_i64(h, "epoch", current_epoch());
    nvs_set_u32(h, "pats", s_pet.total_pats);
    err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "pet save commit failed: %s", esp_err_to_name(err));
    }
}

void pet_storage_tick_1s(void) {
    pet_core_tick_1s(&s_pet, current_epoch());
    s_save_ticks++;
    if (s_save_ticks >= PET_SAVE_PERIOD_SEC) {
        s_save_ticks = 0U;
        pet_storage_save();
    }
}
