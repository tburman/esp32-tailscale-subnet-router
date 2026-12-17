/* Host stub of freertos/idf_additions.h: ESP-IDF's capability-aware
 * task creation, which places the stack in SPIRAM.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

BaseType_t xTaskCreateWithCaps(TaskFunction_t fn, const char *name,
                              uint32_t stack_depth, void *arg,
                              UBaseType_t prio, TaskHandle_t *handle,
                              UBaseType_t caps);
void vTaskDeleteWithCaps(TaskHandle_t t);
