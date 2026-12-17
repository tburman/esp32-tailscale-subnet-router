/* Host stub of lwIP's prot/tcp.h: only the header fields the ACL reads.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"

struct tcp_hdr {
    u16_t src;
    u16_t dest;
    u32_t seqno;
    u32_t ackno;
    u16_t _hdrlen_rsvd_flags;
    u16_t wnd;
    u16_t chksum;
    u16_t urgp;
} __attribute__((packed));
