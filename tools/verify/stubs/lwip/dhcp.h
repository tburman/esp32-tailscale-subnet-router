/* Host stub of lwIP's dhcp.h: the fields the routing hook reads
 * (server_ip_addr) plus the netif DHCP flag.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"
#include "lwip/ip_addr.h"

struct netif;

struct dhcp {
    ip_addr_t server_ip_addr;
    ip4_addr_t offered_ip_addr;
    ip4_addr_t offered_sn_mask;
    ip4_addr_t offered_gw_addr;
    u32_t offered_t0_lease;
    u32_t offered_t1_renew;
    u32_t offered_t2_rebind;
};

#define netif_dhcp_data(netif) ((struct dhcp *)(netif)->dhcp)

void dhcp_start(struct netif *netif);
