/* Host stub of freertos/task.h.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "freertos/FreeRTOS.h"

typedef struct verify_task *TaskHandle_t;
typedef void (*TaskFunction_t)(void *);

BaseType_t xTaskCreate(TaskFunction_t fn, const char *name,
                       uint32_t stack_depth, void *arg,
                       UBaseType_t prio, TaskHandle_t *handle);
void vTaskDelete(TaskHandle_t t);
