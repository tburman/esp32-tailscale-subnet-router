/* Host-test stub of ESP-IDF's esp_err.h: the error type and the codes used
 * by the code under test. Values match the real header.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

typedef int esp_err_t;

#define ESP_OK              0
#define ESP_FAIL            (-1)
#define ESP_ERR_NO_MEM      0x101
#define ESP_ERR_INVALID_ARG 0x102

#define ESP_ERROR_CHECK(x) (void)(x)
