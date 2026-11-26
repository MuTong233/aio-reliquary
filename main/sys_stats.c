#include "sys_stats.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdbool.h>
#include <string.h>

#define SYS_STATS_MAX_TASKS 16

static TaskStatus_t s_tasks[SYS_STATS_MAX_TASKS];
static configRUN_TIME_COUNTER_TYPE s_prev_total;
static configRUN_TIME_COUNTER_TYPE s_prev_idle;
static bool s_has_baseline;

void sys_stats_sample(sys_stats_t *out) {
    if (!out) return;

    configRUN_TIME_COUNTER_TYPE total_runtime = 0;
    const UBaseType_t count = uxTaskGetSystemState(s_tasks, SYS_STATS_MAX_TASKS, &total_runtime);

    configRUN_TIME_COUNTER_TYPE idle_runtime = 0;
    bool found_idle = false;
    for (UBaseType_t i = 0; i < count; i++) {
        if (s_tasks[i].pcTaskName &&
            (strcmp(s_tasks[i].pcTaskName, "IDLE") == 0 ||
             strcmp(s_tasks[i].pcTaskName, "IDLE0") == 0)) {
            idle_runtime = s_tasks[i].ulRunTimeCounter;
            found_idle = true;
            break;
        }
    }

    uint32_t cpu = 0;
    if (found_idle && s_has_baseline) {
        const configRUN_TIME_COUNTER_TYPE d_total = total_runtime - s_prev_total;
        const configRUN_TIME_COUNTER_TYPE d_idle = idle_runtime - s_prev_idle;
        if (d_total > 0 && d_idle <= d_total) {
            cpu = (uint32_t)(((uint64_t)(d_total - d_idle) * 100ULL + (d_total / 2)) / d_total);
            if (cpu > 100) cpu = 100;
        }
    }

    if (found_idle) {
        s_prev_total = total_runtime;
        s_prev_idle = idle_runtime;
        s_has_baseline = true;
    }

    out->cpu_percent = cpu;
    out->free_heap_kb = (uint32_t)(esp_get_free_heap_size() / 1024U);
    out->largest_dma_kb = (uint32_t)(heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024U);
    out->task_count = (uint32_t)count;
    out->uptime_sec = (uint32_t)(esp_timer_get_time() / 1000000ULL);
}
