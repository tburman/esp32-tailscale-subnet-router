/* Host stub for freertos/task.h. SPDX-License-Identifier: MIT */
#pragma once

#include "freertos/FreeRTOS.h"

typedef void *TaskHandle_t;
typedef void (*TaskFunction_t)(void *);

/* The host test never starts the relay tasks. */
static inline void vTaskDelay(TickType_t ticks) { (void)ticks; }
