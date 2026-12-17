/* Host stub for freertos/semphr.h. SPDX-License-Identifier: MIT */
#pragma once

#include "freertos/FreeRTOS.h"

typedef void *SemaphoreHandle_t;

/* Single-threaded host test: the mutex is a non-NULL handle that never
 * contends, so cache_get/cache_put take their real code paths. */
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (SemaphoreHandle_t)1; }

static inline BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t wait)
{
    (void)s; (void)wait;
    return pdTRUE;
}

static inline BaseType_t xSemaphoreGive(SemaphoreHandle_t s)
{
    (void)s;
    return pdTRUE;
}
