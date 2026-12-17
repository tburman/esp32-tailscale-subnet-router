/* Host stub of lwIP's ip4_addr.h.
 *
 * Struct layout matters: the firmware reaches into `addr` directly
 * (dest->addr, mask->addr), so it is the same single uint32_t here.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"
#include "lwip/def.h"

struct ip4_addr {
    u32_t addr;
};
typedef struct ip4_addr ip4_addr_t;

#define IPADDR4_INIT(u32val) { u32val }
#define IP4_ADDR(ipaddr, a, b, c, d) \
    (ipaddr)->addr = PP_HTONL(((u32_t)(a) << 24) | ((u32_t)(b) << 16) | \
                             ((u32_t)(c) << 8) | (u32_t)(d))
#define ip4_addr1(ipaddr) (((ipaddr)->addr & 0xFF000000UL) >> 24)
#define ip4_addr2(ipaddr) (((ipaddr)->addr & 0x00FF0000UL) >> 16)
#define ip4_addr3(ipaddr) (((ipaddr)->addr & 0x0000FF00UL) >> 8)
#define ip4_addr4(ipaddr) ((ipaddr)->addr & 0x000000FFUL)
#define ip4_addr1_16(ipaddr) ((u16_t)(((ipaddr)->addr & 0xFF000000UL) >> 24))
#define ip4_addr2_16(ipaddr) ((u16_t)(((ipaddr)->addr & 0x00FF0000UL) >> 16))
#define ip4_addr3_16(ipaddr) ((u16_t)(((ipaddr)->addr & 0x0000FF00UL) >> 8))
#define ip4_addr4_16(ipaddr) ((u16_t)((ipaddr)->addr & 0x000000FFUL))

#define ip4_addr_get_u32(src_ipaddr) ((src_ipaddr)->addr)
#define ip4_addr_set_u32(dest_ipaddr, src_u32) ((dest_ipaddr)->addr = (src_u32))
#define ip4_addr_set_zero(ipaddr) ((ipaddr)->addr = 0)
#define ip4_addr_set_any(ipaddr) ((ipaddr)->addr = 0)
#define ip4_addr_isany_val(ipaddr) ((ipaddr).addr == 0)
#define ip4_addr_isany(ipaddr) ((ipaddr)->addr == 0)
#define ip4_addr_cmp(addr1, addr2) ((addr1)->addr == (addr2)->addr)
#define ip4_addr_netcmp(addr1, addr2, mask) \
    (((addr1)->addr & (mask)->addr) == ((addr2)->addr & (mask)->addr))
#define ip4_addr_isbroadcast(ipaddr, netif) 0
#define ip4_addr_ismulticast(ipaddr) (((ipaddr)->addr & PP_HTONL(0xF0000000UL)) == PP_HTONL(0xE0000000UL))
#define ip4_addr_isloopback(ipaddr) (((ipaddr)->addr & PP_HTONL(0xFF000000UL)) == PP_HTONL(0x7F000000UL))
#define ip4_addr_set(dest, src) ((dest)->addr = ((src)->addr))
#define ip4_addr_copy(dest, src) ((dest).addr = (src).addr)
#define IP4_ADDR_ANY (&(ip4_addr_t)IPADDR4_INIT(0))

#define IPSTR "%d.%d.%d.%d"
#define IP2STR(ipaddr) \
    ip4_addr1_16(ipaddr), ip4_addr2_16(ipaddr), ip4_addr3_16(ipaddr), ip4_addr4_16(ipaddr)
#define IPADDR2STR(ipaddr) \
    ip4_addr1_16(ip_2_ip4(ipaddr)), ip4_addr2_16(ip_2_ip4(ipaddr)), \
    ip4_addr3_16(ip_2_ip4(ipaddr)), ip4_addr4_16(ip_2_ip4(ipaddr))
