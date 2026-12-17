/* Host stub for esp_log.h. SPDX-License-Identifier: MIT */
#pragma once

#include <stdio.h>
#include <stdarg.h>

/* Logging is silent in the host test: the bugs under test are about what the
 * code does with hostile input, not about the log text, so the macros only
 * keep their arguments from warning as unused. */
static inline void esp_log_stub_sink(const char *tag)
{
    (void)tag;
}

#define ESP_LOGE(tag, fmt, ...) esp_log_stub_sink(tag)
#define ESP_LOGW(tag, fmt, ...) esp_log_stub_sink(tag)
#define ESP_LOGI(tag, fmt, ...) esp_log_stub_sink(tag)
#define ESP_LOGD(tag, fmt, ...) esp_log_stub_sink(tag)
#define ESP_LOGV(tag, fmt, ...) esp_log_stub_sink(tag)

typedef int (*vprintf_like_t)(const char *fmt, va_list args);
vprintf_like_t esp_log_set_vprintf(vprintf_like_t fn);
