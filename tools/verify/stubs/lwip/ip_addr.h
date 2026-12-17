/* Host stub of lwIP's ip_addr.h: IPv4-only, as this firmware is built.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"
#include "lwip/def.h"
#include "lwip/ip4_addr.h"

#define IPADDR_TYPE_V4 0

/* Real lwIP keeps the address in a union (ip6 builds have both members);
 * this firmware is IPv4-only, so the union holds just the IPv4 address but
 * keeps the `u_addr.ip4` spelling the source uses. */
typedef struct ip_addr {
    union {
        ip4_addr_t ip4;
    } u_addr;
} ip_addr_t;


#define IP_IS_V4(ipaddr) 1
#define IP_IS_V6(ipaddr) 0
#define IP_IS_ANY_TYPE_VAL(ipaddr) 0
#define IP_SET_TYPE_VAL(ipaddr, iptype) do { } while (0)
#define ip_2_ip4(ipaddr) (&((ipaddr)->u_addr.ip4))
#define ip4_2_ip4(ipaddr) (ipaddr)
#define ip_addr_copy(dest, src) do { (dest) = (src); } while (0)
#define ip_addr_set_any_val(isipv6, ipaddr) do { ip4_addr_set_zero(ip_2_ip4(&(ipaddr))); } while (0)

#define ip_addr_isany(ipaddr) ip4_addr_isany_val(*(ip_2_ip4(ipaddr)))
#define ip_addr_isany_val(ipaddr) ip4_addr_isany_val(*(ip_2_ip4(&(ipaddr))))
#define ip_addr_get_u32(ipaddr) ip4_addr_get_u32(ip_2_ip4(ipaddr))
#define ip_addr_cmp(ip1, ip2) ip4_addr_cmp(ip_2_ip4(ip1), ip_2_ip4(ip2))
#define ip_addr_set_ip4_u32(ipaddr, val) ip4_addr_set_u32(ip_2_ip4(ipaddr), val)
