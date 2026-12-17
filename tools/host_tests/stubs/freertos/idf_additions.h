/* Host stub for freertos/idf_additions.h (ESP-IDF PSRAM-stack helpers).
 * SPDX-License-Identifier: MIT */
#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static inline BaseType_t xTaskCreateWithCaps(TaskFunction_t code, const char *name,
                                             uint32_t stack, void *arg,
                                             UBaseType_t prio, TaskHandle_t *out,
                                             UBaseType_t caps)
{
    (void)code; (void)name; (void)stack; (void)arg; (void)prio; (void)caps;
    if (out) *out = (TaskHandle_t)1;
    return pdPASS;
}

static inline void vTaskDeleteWithCaps(TaskHandle_t h) { (void)h; }
