/* Test-only injection for main/log_capture.c: expose the static hook and
 * redirect the static RTC ring to the test's symbol. Included with
 * -include when building the host property test.
 *
 * The stub headers are pulled in first, while `static` still means what it
 * says; only then is `static` emptied, so the file's own statics become
 * visible to the test and the stubs keep their `static inline` helpers.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "esp_log.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "log_capture.h"

#define s_precrash host_precrash_ring
#define static


