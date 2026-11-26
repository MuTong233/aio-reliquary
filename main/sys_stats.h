#pragma once

#include <stdint.h>

typedef struct {
    uint32_t cpu_percent;
    uint32_t free_heap_kb;
    uint32_t largest_dma_kb;
    uint32_t task_count;
    uint32_t uptime_sec;
} sys_stats_t;

void sys_stats_sample(sys_stats_t *out);
