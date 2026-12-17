/* Host-test stub of ESP-IDF's esp_netif_net_stack.h: the lwIP handle of an
 * esp_netif. The implementation lives in test_snmp_ber_prop.c.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "esp_netif.h"
#include "lwip/netif.h"

struct netif *esp_netif_get_netif_impl(esp_netif_t *netif);
esp_err_t esp_netif_get_netif_impl_name(esp_netif_t *netif, char *name);
