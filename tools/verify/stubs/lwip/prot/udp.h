/* Host stub of lwIP's prot/udp.h: only the header fields the ACL reads.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"

struct udp_hdr {
    u16_t src;
    u16_t dest;
    u16_t len;
    u16_t chksum;
} __attribute__((packed));
