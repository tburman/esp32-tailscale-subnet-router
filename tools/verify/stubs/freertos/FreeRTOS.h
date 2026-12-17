/* Host stub of FreeRTOS.h: types and the few primitives used.
 *
 * tick type is 32-bit as CONFIG_FREERTOS_HZ=100 on the target; the
 * conversion macro is exact so no rounding hides a bug.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef uint32_t TickType_t;
typedef int      BaseType_t;
typedef unsigned int UBaseType_t;

#define pdTRUE   1
#define pdFALSE  0
#define pdPASS   pdTRUE
#define pdFAIL   pdFALSE

#define configTICK_RATE_HZ 100
#define portMAX_DELAY ((TickType_t)0xffffffffUL)

#define pdMS_TO_TICKS(ms) \
    ((TickType_t)(((uint64_t)(ms) * (uint64_t)configTICK_RATE_HZ) / 1000ULL))

void vTaskDelay(TickType_t ticks);
TickType_t xTaskGetTickCount(void);
