/* Host-test stub of ESP-IDF's esp_netif.h: the subset snmp_agent.c uses.
 * The implementation in test_snmp_ber_prop.c always reports no interfaces.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct esp_netif_obj esp_netif_t;

esp_netif_t *esp_netif_get_handle_from_ifkey(const char *if_key);
esp_err_t esp_netif_get_mac(esp_netif_t *netif, uint8_t mac[6]);
bool esp_netif_is_netif_up(esp_netif_t *netif);
