/* Host-test stub of lwIP's ip4_addr.h.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

typedef struct ip4_addr {
    uint32_t addr;
} ip4_addr_t;

#define IP4_ADDR(ipaddr, a, b, c, d) \
    ((ipaddr)->addr = ((uint32_t)(d) << 24) | ((uint32_t)(c) << 16) | \
              ((uint32_t)(b) << 8) | (uint32_t)(a))

#define ip4_addr1(ipaddr) (uint8_t)((ipaddr)->addr & 0xff)
#define ip4_addr2(ipaddr) (uint8_t)(((ipaddr)->addr >> 8) & 0xff)
#define ip4_addr3(ipaddr) (uint8_t)(((ipaddr)->addr >> 16) & 0xff)
#define ip4_addr4(ipaddr) (uint8_t)(((ipaddr)->addr >> 24) & 0xff)
