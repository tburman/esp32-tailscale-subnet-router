/* Host stub of the parts of microlink.h the routing hook includes.
 *
 * The firmware includes the real header (external/microlink); this stub
 * exists so the CBMC harness can decide the function results. It mirrors
 * only the declarations lwip_route_hook.c uses.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "ml_config_override.h"
#include "lwip/netif.h"

struct microlink_s;
typedef struct microlink_s microlink_t;

#define MICROLINK_MAX_PEER_ROUTES 8

typedef struct {
    uint32_t network;      /* host byte order */
    uint8_t  prefix_len;
} microlink_route_t;

typedef struct {
    uint32_t vpn_ip;       /* host byte order */
    char hostname[64];
    uint8_t public_key[32];
    bool online;
    bool direct_path;
    bool is_exit_node;
    uint16_t derp_region;
    microlink_route_t subnet_routes[MICROLINK_MAX_PEER_ROUTES];
    uint8_t subnet_route_count;
} microlink_peer_info_t;

bool microlink_wg_has_peer_ip(struct netif *wg_netif, uint32_t ip_nbo);
esp_err_t microlink_pin_wg_output_netif(microlink_t *ml, struct netif *upstream);
int microlink_get_peer_count(const microlink_t *ml);
esp_err_t microlink_get_peer_info(const microlink_t *ml, int index, microlink_peer_info_t *info);
