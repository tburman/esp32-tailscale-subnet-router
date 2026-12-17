/* Host stub for portmacro.h. SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
#include "freertos/FreeRTOS.h"

/* Single-threaded host build: the critical sections are no-ops. */
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0

#define taskENTER_CRITICAL(mux) do { (void)(mux); } while (0)
#define taskEXIT_CRITICAL(mux)  do { (void)(mux); } while (0)

typedef uint32_t StackType_t;
typedef uint32_t UBaseType_t;
