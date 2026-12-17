/* Host stub for nvs.h. SPDX-License-Identifier: MIT */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "stub_common.h"

typedef uint32_t nvs_handle_t;

#define NVS_READONLY  0
#define NVS_READWRITE 1

static inline esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *out)
{
    (void)ns; (void)mode;
    if (out) *out = 1;
    return ESP_FAIL;   /* no persisted settings in the host test: defaults apply */
}

static inline void nvs_close(nvs_handle_t h) { (void)h; }
static inline esp_err_t nvs_get_u8(nvs_handle_t h, const char *k, uint8_t *v)
{ (void)h; (void)k; (void)v; return ESP_FAIL; }
static inline esp_err_t nvs_set_u8(nvs_handle_t h, const char *k, uint8_t v)
{ (void)h; (void)k; (void)v; return ESP_FAIL; }
static inline esp_err_t nvs_get_str(nvs_handle_t h, const char *k, char *v, size_t *l)
{ (void)h; (void)k; (void)v; (void)l; return ESP_FAIL; }
static inline esp_err_t nvs_set_str(nvs_handle_t h, const char *k, const char *v)
{ (void)h; (void)k; (void)v; return ESP_FAIL; }
static inline esp_err_t nvs_erase_key(nvs_handle_t h, const char *k)
{ (void)h; (void)k; return ESP_FAIL; }
static inline esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_FAIL; }
