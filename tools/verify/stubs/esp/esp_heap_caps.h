/* Host stub of esp_heap_caps.h: capability-flagged allocation becomes
 * plain allocation, SPIRAM and internal memory being one heap here.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#define MALLOC_CAP_SPIRAM      (1 << 10)
#define MALLOC_CAP_INTERNAL    (1 << 11)
#define MALLOC_CAP_8BIT        (1 << 2)
#define MALLOC_CAP_DEFAULT     0

void *heap_caps_malloc(size_t size, uint32_t caps);
void *heap_caps_calloc(size_t n, size_t size, uint32_t caps);
void *heap_caps_realloc(void *ptr, size_t size, uint32_t caps);
void  heap_caps_free(void *ptr);
size_t heap_caps_get_free_size(uint32_t caps);
