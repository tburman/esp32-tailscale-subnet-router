/* Host stub of lwIP's ip4.h / ip.h: the forwarding entry point the
 * routing hook wraps.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"
#include "lwip/err.h"
#include "lwip/pbuf.h"
#include "lwip/netif.h"
#include "lwip/prot/ip4.h"

struct netif *ip4_route(const ip4_addr_t *dest);
struct netif *ip4_route_src(const ip4_addr_t *src, const ip4_addr_t *dest);
err_t ip4_input(struct pbuf *p, struct netif *inp);
err_t ip_napt_forward(struct pbuf *p, struct ip_hdr *iphdr,
                      struct netif *inp, struct netif *outp);
