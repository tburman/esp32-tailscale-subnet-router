/* Host stub of lwIP's dns.h: the resolver table the hook consults.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"
#include "lwip/ip_addr.h"

const ip_addr_t *dns_getserver(u8_t numdns);
