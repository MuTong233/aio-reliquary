// Native ESP-IDF 6.1.1 ADC1 resistor-ladder 3-button driver (no external components).
#include "bsp_button.h"
#include "bsp_pins.h"
#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "bsp_btn";

#define BSP_BTN_ATTEN            ADC_ATTEN_DB_12
#define BSP_BTN_POLL_US          (10LL * 1000LL)
#define BSP_BTN_SAMPLE_COUNT     3
#define BSP_BTN_DEBOUNCE_TICKS   2
#define BSP_BTN_DOUBLE_WINDOW_US (280LL * 1000LL)

static const uint16_t BTN_MV[BSP_BTN_COUNT][2] = BSP_BTN_MV_TABLE;

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t         s_cali;
static esp_timer_handle_t        s_timer;
static bsp_btn_cb_t              s_cb;
static void                     *s_user;
static volatile bool             s_ready;

static int      s_cand_btn = -1;
static int      s_cand_ticks;
static int      s_active_btn = -1;
static int      s_rel_ticks;
static int64_t  s_press_us;
static bool     s_long_fired;
static int      s_pending_click_btn = -1;
static int64_t  s_pending_deadline_us;

static int decode_key_mv(int mv) {
    if (mv < 0 || mv >= BSP_BTN_MV_RELEASED_MIN) return -1;
    for (int i = 0; i < BSP_BTN_COUNT; i++) {
        if (mv >= BTN_MV[i][0] && mv < BTN_MV[i][1]) {
            return i;
        }
    }
    return -1;
}

static int read_averaged_mv(void) {
    if (!s_adc || !s_cali) return -1;
    int sum = 0;
    for (int i = 0; i < BSP_BTN_SAMPLE_COUNT; i++) {
        int raw = 0;
        if (adc_oneshot_read(s_adc, BSP_BTN_ADC_CHANNEL, &raw) != ESP_OK) {
            return -1;
        }
        sum += raw;
    }
    int mv = -1;
    if (adc_cali_raw_to_voltage(s_cali, sum / BSP_BTN_SAMPLE_COUNT, &mv) != ESP_OK) {
        return -1;
    }
    return mv;
}

static void emit_event(int btn, bsp_btn_ev_t ev) {
    if (!s_ready || !s_cb || btn < 0 || btn >= BSP_BTN_COUNT) return;
    s_cb((bsp_btn_t)btn, ev, s_user);
}

static void reset_state_machine(void) {
    s_cand_btn = -1;
    s_cand_ticks = 0;
    s_active_btn = -1;
    s_rel_ticks = 0;
    s_press_us = 0;
    s_long_fired = false;
    s_pending_click_btn = -1;
    s_pending_deadline_us = 0;
}

static void button_poll_cb(void *arg) {
    (void)arg;
    if (!s_ready) return;

    const int64_t now_us = esp_timer_get_time();
    const int mv = read_averaged_mv();
    const int key = decode_key_mv(mv);

    if (s_active_btn < 0) {
        if (s_pending_click_btn >= 0 && now_us >= s_pending_deadline_us) {
            const int pending = s_pending_click_btn;
            s_pending_click_btn = -1;
            emit_event(pending, BSP_BTN_CLICK);
        }

        if (key >= 0) {
            if (key == s_cand_btn) {
                s_cand_ticks++;
            } else {
                s_cand_btn = key;
                s_cand_ticks = 1;
            }
            if (s_cand_ticks >= BSP_BTN_DEBOUNCE_TICKS) {
                s_active_btn = key;
                s_rel_ticks = 0;
                s_cand_btn = -1;
                s_cand_ticks = 0;
                s_press_us = now_us;
                s_long_fired = false;
                emit_event(s_active_btn, BSP_BTN_PRESS);
            }
        } else {
            s_cand_btn = -1;
            s_cand_ticks = 0;
        }
        return;
    }

    // Active key locked: ignore intermediate key windows during bounce/release sweep.
    if (mv >= BSP_BTN_MV_RELEASED_MIN) {
        s_rel_ticks++;
        if (s_rel_ticks >= BSP_BTN_DEBOUNCE_TICKS) {
            const int released = s_active_btn;
            const bool was_long = s_long_fired;
            s_active_btn = -1;
            s_rel_ticks = 0;
            s_long_fired = false;

            emit_event(released, BSP_BTN_RELEASE);

            if (!was_long) {
                if (s_pending_click_btn == released && now_us <= s_pending_deadline_us) {
                    s_pending_click_btn = -1;
                    emit_event(released, BSP_BTN_DOUBLE);
                } else {
                    if (s_pending_click_btn >= 0) {
                        const int prev = s_pending_click_btn;
                        s_pending_click_btn = -1;
                        emit_event(prev, BSP_BTN_CLICK);
                    }
                    s_pending_click_btn = released;
                    s_pending_deadline_us = now_us + BSP_BTN_DOUBLE_WINDOW_US;
                }
            }
        }
        return;
    }

    s_rel_ticks = 0;
    if (!s_long_fired &&
        (now_us - s_press_us) >= (int64_t)BSP_BTN_LONG_PRESS_MS * 1000LL) {
        s_long_fired = true;
        s_pending_click_btn = -1;
        emit_event(s_active_btn, BSP_BTN_LONG);
    }
}

static esp_err_t button_cleanup(void) {
    esp_err_t first_err = ESP_OK;
    s_ready = false;
    s_cb = NULL;
    s_user = NULL;
    reset_state_machine();

    if (s_timer) {
        (void)esp_timer_stop(s_timer);
        esp_err_t e = esp_timer_delete(s_timer);
        if (e != ESP_OK) {
            ESP_LOGE(TAG, "button timer delete failed: %s", esp_err_to_name(e));
            first_err = e;
        } else {
            s_timer = NULL;
        }
    }
    if (s_cali) {
        esp_err_t e = adc_cali_delete_scheme_curve_fitting(s_cali);
        if (e != ESP_OK) {
            ESP_LOGE(TAG, "ADC cali delete failed: %s", esp_err_to_name(e));
            if (first_err == ESP_OK) first_err = e;
        } else {
            s_cali = NULL;
        }
    }
    if (s_adc) {
        esp_err_t e = adc_oneshot_del_unit(s_adc);
        if (e != ESP_OK) {
            ESP_LOGE(TAG, "ADC unit delete failed: %s", esp_err_to_name(e));
            if (first_err == ESP_OK) first_err = e;
        } else {
            s_adc = NULL;
        }
    }
    return first_err;
}

esp_err_t bsp_button_init(bsp_btn_cb_t cb, void *user) {
    if (s_ready) {
        s_cb = cb;
        s_user = user;
        return ESP_OK;
    }
    if (s_adc || s_cali || s_timer) {
        ESP_LOGE(TAG, "Previous button cleanup incomplete");
        return ESP_ERR_INVALID_STATE;
    }

    s_cb = cb;
    s_user = user;
    reset_state_machine();

    const adc_oneshot_unit_init_cfg_t ucfg = { .unit_id = BSP_BTN_ADC_UNIT };
    esp_err_t e = adc_oneshot_new_unit(&ucfg, &s_adc);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "adc_oneshot_new_unit failed: %s", esp_err_to_name(e));
        s_adc = NULL;
        (void)button_cleanup();
        return e;
    }

    const adc_oneshot_chan_cfg_t ch_cfg = {
        .atten = BSP_BTN_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    e = adc_oneshot_config_channel(s_adc, BSP_BTN_ADC_CHANNEL, &ch_cfg);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "adc_oneshot_config_channel failed: %s", esp_err_to_name(e));
        (void)button_cleanup();
        return e;
    }

    const adc_cali_curve_fitting_config_t cal_cfg = {
        .unit_id = BSP_BTN_ADC_UNIT,
        .chan = BSP_BTN_ADC_CHANNEL,
        .atten = BSP_BTN_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    e = adc_cali_create_scheme_curve_fitting(&cal_cfg, &s_cali);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "adc_cali_create_scheme_curve_fitting failed: %s", esp_err_to_name(e));
        (void)button_cleanup();
        return e;
    }

    const esp_timer_create_args_t targs = {
        .callback = button_poll_cb,
        .name = "bsp_btn",
    };
    e = esp_timer_create(&targs, &s_timer);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "esp_timer_create failed: %s", esp_err_to_name(e));
        (void)button_cleanup();
        return e;
    }

    s_ready = true;
    e = esp_timer_start_periodic(s_timer, BSP_BTN_POLL_US);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "esp_timer_start_periodic failed: %s", esp_err_to_name(e));
        (void)button_cleanup();
        return e;
    }

    ESP_LOGI(TAG, "Buttons ready: ADC1_CH%d (short=%dms long=%dms)",
             BSP_BTN_ADC_CHANNEL, BSP_BTN_SHORT_PRESS_MS, BSP_BTN_LONG_PRESS_MS);
    return ESP_OK;
}

int bsp_button_read_mv(void) {
    if (!s_adc || !s_cali) return -1;
    int raw = 0;
    int mv = -1;
    if (adc_oneshot_read(s_adc, BSP_BTN_ADC_CHANNEL, &raw) != ESP_OK) return -1;
    if (adc_cali_raw_to_voltage(s_cali, raw, &mv) != ESP_OK) return -1;
    return mv;
}

esp_err_t bsp_button_prepare_deep_sleep(int *level) {
    if (level) *level = 0;

    esp_err_t err = button_cleanup();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Button cleanup incomplete before sleep: %s", esp_err_to_name(err));
        return err;
    }

    const gpio_num_t pin = (gpio_num_t)BSP_BTN_GPIO;
    err = gpio_set_direction(pin, GPIO_MODE_INPUT);
    if (err == ESP_OK) err = gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "GPIO%d input switch failed: %s", (int)pin, esp_err_to_name(err));
        return err;
    }

    vTaskDelay(pdMS_TO_TICKS(20));
    if (level) *level = gpio_get_level(pin);
    ESP_LOGI(TAG, "Buttons released for deep sleep: GPIO%d=%d", (int)pin, level ? *level : -1);
    return ESP_OK;
}
