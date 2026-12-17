/* Host stub of lwIP's inet.h (only the string helpers the relay uses).
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"
#include "lwip/ip4_addr.h"

int ip4addr_aton(const char *cp, ip4_addr_t *addr);
char *ip4addr_ntoa(const ip4_addr_t *addr);
