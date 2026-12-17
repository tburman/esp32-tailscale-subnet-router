/* Host stub of freertos/queue.h.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "freertos/FreeRTOS.h"

typedef struct verify_queue *QueueHandle_t;

QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t item_size);
BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t ticks);
BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t ticks);
void vQueueDelete(QueueHandle_t q);
