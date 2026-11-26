// Direct LVGL 9.6.0 + esp_lcd integration with semaphore-backed DMA flush wait
// and 32-bit RGB565 byte-swap + interior-row fast path.
#include "bsp_display.h"
#include "bsp_display_rounding.h"
#include "bsp_pins.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"
#include <string.h>

static const char *TAG = "bsp_lvgl";

#define BSP_LVGL_DRAW_BUFFER_LINES 24
#define BSP_LVGL_TASK_STACK_BYTES  10240
#define BSP_LVGL_TASK_PRIORITY     4

static lv_display_t     *s_disp;
static uint8_t          *s_buf1;
static uint8_t          *s_buf2;
static SemaphoreHandle_t s_lock;
static SemaphoreHandle_t s_flush_sem;
static TaskHandle_t      s_task;
static volatile bool     s_task_run;
static bool              s_lvgl_inited;

static int64_t           s_fps_window_us;
static uint32_t          s_frame_count;
static volatile uint32_t s_fps;
static volatile uint32_t s_last_frame_ms;

static uint32_t lvgl_tick_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

static inline void swap_rgb565_span(uint16_t *p, int32_t count) {
    if (count <= 0) return;
    if (((uintptr_t)p & 3U) != 0U) {
        const uint16_t v = *p;
        *p++ = (uint16_t)((v >> 8) | (v << 8));
        count--;
    }
    uint32_t *p32 = (uint32_t *)p;
    int32_t pairs = count >> 1;
    while (pairs-- > 0) {
        const uint32_t v = *p32;
        *p32++ = ((v & 0x00FF00FFu) << 8) | ((v & 0xFF00FF00u) >> 8);
    }
    if (count & 1) {
        uint16_t *tail = (uint16_t *)p32;
        const uint16_t v = *tail;
        *tail = (uint16_t)((v >> 8) | (v << 8));
    }
}

static bool on_color_trans_done(esp_lcd_panel_io_handle_t panel_io,
                                esp_lcd_panel_io_event_data_t *edata,
                                void *user_ctx) {
    (void)panel_io;
    (void)edata;
    (void)user_ctx;
    BaseType_t high_prio_woken = pdFALSE;
    if (s_flush_sem) {
        xSemaphoreGiveFromISR(s_flush_sem, &high_prio_woken);
    }
    return high_prio_woken == pdTRUE;
}

static void lvgl_flush_wait_cb(lv_display_t *disp) {
    (void)disp;
    if (s_flush_sem) {
        (void)xSemaphoreTake(s_flush_sem, pdMS_TO_TICKS(100));
    }
}

static void lvgl_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    esp_lcd_panel_handle_t panel = bsp_display_panel();
    if (!panel || !area || !px_map) {
        if (s_flush_sem) xSemaphoreGive(s_flush_sem);
        return;
    }

    const int32_t width = lv_area_get_width(area);
    const int32_t height = lv_area_get_height(area);
    uint16_t *pixels = (uint16_t *)px_map;

    if (area->y1 >= BSP_LVGL_SCREEN_RADIUS &&
        area->y2 < (BSP_LCD_H - BSP_LVGL_SCREEN_RADIUS)) {
        swap_rgb565_span(pixels, width * height);
    } else {
        for (int32_t y = area->y1; y <= area->y2; ++y) {
            uint16_t *row = pixels + (size_t)(y - area->y1) * (size_t)width;
            int32_t visible_x1 = 0;
            int32_t visible_x2 = 0;
            if (!bsp_display_rounded_row_span(y, BSP_LCD_W, BSP_LCD_H,
                                              BSP_LVGL_SCREEN_RADIUS, &visible_x1,
                                              &visible_x2)) {
                memset(row, 0, (size_t)width * sizeof(uint16_t));
                continue;
            }
            const int32_t left_end = visible_x1 > area->x2 ? area->x2 : visible_x1 - 1;
            if (left_end >= area->x1) {
                memset(row, 0, (size_t)(left_end - area->x1 + 1) * sizeof(uint16_t));
            }
            const int32_t right_start = visible_x2 < area->x1 ? area->x1 : visible_x2 + 1;
            if (right_start <= area->x2) {
                memset(row + (right_start - area->x1), 0,
                       (size_t)(area->x2 - right_start + 1) * sizeof(uint16_t));
            }
            const int32_t vis_start = visible_x1 > area->x1 ? visible_x1 : area->x1;
            const int32_t vis_end = visible_x2 < area->x2 ? visible_x2 : area->x2;
            if (vis_start <= vis_end) {
                swap_rgb565_span(row + (vis_start - area->x1), vis_end - vis_start + 1);
            }
        }
    }

    if (s_flush_sem) {
        (void)xSemaphoreTake(s_flush_sem, 0);
    }

    const bool is_last = lv_display_flush_is_last(disp);
    esp_err_t err = esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1,
                                              area->x2 + 1, area->y2 + 1, px_map);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_lcd_panel_draw_bitmap failed: %s", esp_err_to_name(err));
        if (s_flush_sem) xSemaphoreGive(s_flush_sem);
    } else if (is_last) {
        const int64_t now_us = esp_timer_get_time();
        s_last_frame_ms = (uint32_t)(now_us / 1000ULL);
        s_frame_count++;
        const int64_t elapsed = now_us - s_fps_window_us;
        if (elapsed >= 1000000LL) {
            s_fps = (uint32_t)(((uint64_t)s_frame_count * 1000000ULL + (uint64_t)(elapsed / 2)) /
                               (uint64_t)elapsed);
            s_frame_count = 0;
            s_fps_window_us = now_us;
        }
    }
}

static void lvgl_task(void *arg) {
    (void)arg;
    while (s_task_run) {
        uint32_t wait_ms = 16;
        if (xSemaphoreTakeRecursive(s_lock, portMAX_DELAY) == pdTRUE) {
            wait_ms = lv_timer_handler();
            xSemaphoreGiveRecursive(s_lock);
        }
        if (wait_ms == LV_NO_TIMER_READY || wait_ms > 50) {
            wait_ms = 50;
        } else if (wait_ms < 1) {
            wait_ms = 1;
        }
        vTaskDelay(pdMS_TO_TICKS(wait_ms));
    }
    vTaskDelete(NULL);
}

static void lvgl_cleanup_partial(void) {
    s_task_run = false;
    if (s_disp) {
        lv_display_delete(s_disp);
        s_disp = NULL;
    }
    if (s_buf1) {
        heap_caps_free(s_buf1);
        s_buf1 = NULL;
    }
    if (s_buf2) {
        heap_caps_free(s_buf2);
        s_buf2 = NULL;
    }
    if (s_flush_sem) {
        vSemaphoreDelete(s_flush_sem);
        s_flush_sem = NULL;
    }
    if (s_lock) {
        vSemaphoreDelete(s_lock);
        s_lock = NULL;
    }
}

lv_display_t *bsp_lvgl_init(void) {
    if (s_disp) return s_disp;

    esp_lcd_panel_handle_t panel = bsp_display_panel();
    esp_lcd_panel_io_handle_t io = bsp_display_io();
    if (!panel || !io) {
        ESP_LOGE(TAG, "Call bsp_display_init() before bsp_lvgl_init()");
        return NULL;
    }

    s_lock = xSemaphoreCreateRecursiveMutex();
    s_flush_sem = xSemaphoreCreateBinary();
    if (!s_lock || !s_flush_sem) {
        ESP_LOGE(TAG, "Failed to create LVGL synchronization objects");
        lvgl_cleanup_partial();
        return NULL;
    }

    const size_t buf_bytes = (size_t)BSP_LCD_W * BSP_LVGL_DRAW_BUFFER_LINES * sizeof(uint16_t);
    s_buf1 = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_buf2 = heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!s_buf1 || !s_buf2) {
        ESP_LOGE(TAG, "Failed to allocate LVGL DMA buffers (%u bytes x2)", (unsigned)buf_bytes);
        lvgl_cleanup_partial();
        return NULL;
    }

    if (!s_lvgl_inited) {
        lv_init();
        lv_tick_set_cb(lvgl_tick_ms);
        s_lvgl_inited = true;
    }

    s_disp = lv_display_create(BSP_LCD_W, BSP_LCD_H);
    if (!s_disp) {
        ESP_LOGE(TAG, "lv_display_create failed");
        lvgl_cleanup_partial();
        return NULL;
    }

    lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(s_disp, s_buf1, s_buf2, buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_disp, lvgl_flush_cb);
    lv_display_set_flush_wait_cb(s_disp, lvgl_flush_wait_cb);

    const esp_lcd_panel_io_callbacks_t cbs = {
        .on_color_trans_done = on_color_trans_done,
    };
    esp_err_t err = esp_lcd_panel_io_register_event_callbacks(io, &cbs, s_disp);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_lcd_panel_io_register_event_callbacks failed: %s",
                 esp_err_to_name(err));
        lvgl_cleanup_partial();
        return NULL;
    }

    s_fps = 0;
    s_frame_count = 0;
    s_fps_window_us = esp_timer_get_time();
    s_last_frame_ms = (uint32_t)(s_fps_window_us / 1000ULL);

    s_task_run = true;
    if (xTaskCreate(lvgl_task, "lvgl", BSP_LVGL_TASK_STACK_BYTES, NULL,
                    BSP_LVGL_TASK_PRIORITY, &s_task) != pdPASS) {
        ESP_LOGE(TAG, "Failed to create LVGL task");
        s_task = NULL;
        lvgl_cleanup_partial();
        return NULL;
    }

    ESP_LOGI(TAG, "LVGL %d.%d.%d ready (%dx%d, 2x%u B DMA, radius=%d)",
             LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH,
             BSP_LCD_W, BSP_LCD_H, (unsigned)buf_bytes, BSP_LVGL_SCREEN_RADIUS);
    return s_disp;
}

bool bsp_lvgl_lock(int timeout_ms) {
    if (!s_disp || !s_lock) return false;
    TickType_t ticks = timeout_ms < 0 ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_lock, ticks) == pdTRUE;
}

void bsp_lvgl_unlock(void) {
    if (s_disp && s_lock) {
        xSemaphoreGiveRecursive(s_lock);
    }
}

uint32_t bsp_lvgl_get_fps(void) {
    if (!s_disp) return 0;
    const uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
    if ((uint32_t)(now_ms - s_last_frame_ms) > 1500U) {
        return 0;
    }
    return s_fps;
}
