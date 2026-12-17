/* Host stub: the route lookup lwIP falls back to; the test defines it. */
#ifndef STUB_LWIP_IP4_H
#define STUB_LWIP_IP4_H

#include "lwip/netif.h"
#include "lwip/prot/ip4.h"

struct netif *ip4_route(const ip4_addr_t *dest);
struct netif *ip4_route_src(const ip4_addr_t *src, const ip4_addr_t *dest);

#endif
