/* Host-test stub of lwIP's netif.h: the fields snmp_agent.c touches
 * (name, num, next, the input/output function pointers) and is_up.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lwip/ip4_addr.h"
#include "lwip/pbuf.h"

typedef int8_t err_t;
struct netif;
typedef err_t (*netif_input_fn)(struct pbuf *p, struct netif *inp);
typedef err_t (*netif_linkoutput_fn)(struct netif *netif, struct pbuf *p);
typedef err_t (*netif_output_fn)(struct netif *netif, struct pbuf *p,
                 const ip4_addr_t *ipaddr);

struct netif {
    struct netif *next;
    ip4_addr_t ip_addr;
    ip4_addr_t netmask;
    ip4_addr_t gw;
    netif_input_fn input;
    netif_output_fn output;
    netif_linkoutput_fn linkoutput;
    void *state;
    uint8_t num;
    uint8_t flags;
    char name[2];
    uint8_t hwaddr_len;
    uint8_t hwaddr[8];
};

extern struct netif *netif_list;

#define NETIF_FLAG_UP 0x01u

static inline bool netif_is_up(const struct netif *n)
{
    return (n->flags & NETIF_FLAG_UP) != 0;
}

static inline const ip4_addr_t *netif_ip4_addr(const struct netif *n)
{
    return &n->ip_addr;
}
