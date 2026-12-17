/* Host stub for esp_netif.h. SPDX-License-Identifier: MIT */
#pragma once

#include <stdint.h>

#include "stub_common.h"

typedef void esp_netif_t;

typedef enum {
    ESP_NETIF_DNS_MAIN = 0,
    ESP_NETIF_DNS_BACKUP,
    ESP_NETIF_DNS_FALLBACK,
    ESP_NETIF_DNS_MAX,
} esp_netif_dns_type_t;

typedef struct {
    struct {
        struct {
            struct { uint32_t addr; } ip4;
        } u_addr;
    } ip;
} esp_netif_dns_info_t;

/* Only pick_upstream() uses these, and the host test never runs the tasks. */
static inline esp_netif_t *esp_netif_get_handle_from_ifkey(const char *key)
{
    (void)key;
    return 0;
}

static inline esp_err_t esp_netif_get_dns_info(esp_netif_t *n, esp_netif_dns_type_t t,
                                               esp_netif_dns_info_t *info)
{
    (void)n; (void)t; (void)info;
    return ESP_FAIL;
}
