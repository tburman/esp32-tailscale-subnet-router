/* Host-test stub of FreeRTOS.h: the types and constants snmp_agent.c uses.
 * Single-threaded implementation in test_snmp_ber_prop.c.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef uint32_t TickType_t;

#define pdPASS           1
#define pdFAIL           0
#define pdTRUE           1
#define pdFALSE          0
#define portMAX_DELAY    0xffffffffu
#define tskIDLE_PRIORITY 0
#define configTICK_RATE_HZ 100

typedef struct {
    const char *pcTaskName;
    UBaseType_t xTaskNumber;
    uint32_t ulRunTimeCounter;
} TaskStatus_t;

typedef struct host_task *TaskHandle_t;
