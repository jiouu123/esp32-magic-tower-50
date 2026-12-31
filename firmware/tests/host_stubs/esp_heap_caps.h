// 主机端 UI 仿真用 heap_caps 桩
#pragma once
#include <stdlib.h>
#include <stddef.h>

#define MALLOC_CAP_DMA 1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT 4
#define MALLOC_CAP_SPIRAM 8

inline void* heap_caps_malloc(size_t n, int caps) { (void)caps; return malloc(n); }
