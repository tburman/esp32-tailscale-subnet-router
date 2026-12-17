/* Host stub for esp_timer.h. SPDX-License-Identifier: MIT */
#pragma once

#include <stdint.h>

/* A monotonic fake clock: the host test advances it to exercise cache
 * expiry deterministically. */
extern int64_t stub_now_us;
static inline int64_t esp_timer_get_time(void) { return stub_now_us; }
