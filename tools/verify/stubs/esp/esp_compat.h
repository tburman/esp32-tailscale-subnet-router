/* Host stub of the ESP-IDF headers the verification harnesses compile
 * against: error codes, logging, timer, heap and FreeRTOS enough for the
 * modules under test to build unchanged.
 *
 * Every macro here is a *stub assumption*: logging is a no-op (or a
 * printf when VERIFY_HOST_LOG is defined), FreeRTOS calls that touch
 * the scheduler are reduced to their observable effect.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---- esp_err.h ---- */
typedef int esp_err_t;
#define ESP_OK              0
#define ESP_FAIL            -1
#define ESP_ERR_NO_MEM      0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_TIMEOUT     0x107
#define ESP_ERR_NOT_FOUND   0x105
const char *esp_err_to_name(esp_err_t code);

/* ---- esp_log.h ---- */
typedef enum { ESP_LOG_NONE, ESP_LOG_ERROR, ESP_LOG_WARN, ESP_LOG_INFO,
               ESP_LOG_DEBUG, ESP_LOG_VERBOSE } esp_log_level_t;
#ifdef VERIFY_HOST_LOG
#include <stdio.h>
#define ESP_LOGE(tag, fmt, ...) printf("[E %s] " fmt "\n", tag, ##__VA_ARGS__)
#define ESP_LOGW(tag, fmt, ...) printf("[W %s] " fmt "\n", tag, ##__VA_ARGS__)
#define ESP_LOGI(tag, fmt, ...) printf("[I %s] " fmt "\n", tag, ##__VA_ARGS__)
#define ESP_LOGD(tag, fmt, ...) printf("[D %s] " fmt "\n", tag, ##__VA_ARGS__)
#else
#define ESP_LOGE(tag, fmt, ...) do { } while (0)
#define ESP_LOGW(tag, fmt, ...) do { } while (0)
#define ESP_LOGI(tag, fmt, ...) do { } while (0)
#define ESP_LOGD(tag, fmt, ...) do { } while (0)
#endif

/* ---- esp_timer.h ---- */
int64_t esp_timer_get_time(void);
uint32_t esp_log_timestamp(void);
