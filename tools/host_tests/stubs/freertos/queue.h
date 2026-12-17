/* Host stub for freertos/queue.h. SPDX-License-Identifier: MIT */
#pragma once

#include "freertos/FreeRTOS.h"

typedef void *QueueHandle_t;

/* The host test drives the parser/cache helpers directly, never the tasks, so
 * the queue is a handle that always reports "nothing queued". */
static inline QueueHandle_t xQueueCreate(UBaseType_t depth, UBaseType_t item_size)
{
    (void)depth; (void)item_size;
    return (QueueHandle_t)1;
}

static inline BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait)
{
    (void)q; (void)item; (void)wait;
    return pdFALSE;
}

static inline BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t wait)
{
    (void)q; (void)item; (void)wait;
    return pdTRUE;
}
