/* Host stub of ESP-IDF's ping/ping_sock.h: the exit-node keepalive.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "lwip/ip_addr.h"

typedef struct esp_ping *esp_ping_handle_t;

typedef struct {
    void (*on_ping_success)(esp_ping_handle_t hdl, void *args);
    void (*on_ping_timeout)(esp_ping_handle_t hdl, void *args);
    void (*on_ping_end)(esp_ping_handle_t hdl, void *args);
    void *cb_args;
} esp_ping_callbacks_t;

typedef struct {
    uint32_t count;
    uint32_t interval_ms;
    uint32_t timeout_ms;
    uint32_t data_size;
    uint32_t task_stack_size;
    uint32_t tos;
    ip_addr_t target_addr;
    ip_addr_t source_addr;
    int8_t interface;
} esp_ping_config_t;

#define ESP_PING_COUNT_INFINITE 0
#define ESP_PING_COUNT_DEFAULT  5
#define ESP_PING_DEFAULT_CONFIG() \
    (esp_ping_config_t){ .count = ESP_PING_COUNT_DEFAULT, .interval_ms = 1000, \
                         .timeout_ms = 1000, .data_size = 32, \
                         .task_stack_size = 2048, .tos = 0 }

esp_err_t esp_ping_new_session(const esp_ping_config_t *config,
                               const esp_ping_callbacks_t *cbs,
                               esp_ping_handle_t *hdl_out);
esp_err_t esp_ping_start(esp_ping_handle_t hdl);
esp_err_t esp_ping_stop(esp_ping_handle_t hdl);
esp_err_t esp_ping_delete_session(esp_ping_handle_t hdl);
