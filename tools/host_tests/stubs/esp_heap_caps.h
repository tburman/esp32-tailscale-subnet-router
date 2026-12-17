/* Host stub for esp_heap_caps.h. SPDX-License-Identifier: MIT */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#define MALLOC_CAP_SPIRAM  (1u << 10)
#define MALLOC_CAP_8BIT    (1u << 2)

static inline void *heap_caps_malloc(size_t n, uint32_t caps) { (void)caps; return malloc(n); }
static inline void *heap_caps_calloc(size_t n, size_t sz, uint32_t caps)
{
    (void)caps;
    return calloc(n, sz);
}
static inline void heap_caps_free(void *p) { free(p); }
