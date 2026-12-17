/* Host stub for lwip/inet.h. SPDX-License-Identifier: MIT */
#pragma once

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>

/* lwIP's byte-order helper macros, same semantics as the lwIP originals. */
#define PP_HTONL(x) ((uint32_t)((((x) & 0x000000ffUL) << 24) | \
                               (((x) & 0x0000ff00UL) <<  8) | \
                               (((x) & 0x00ff0000UL) >>  8) | \
                               (((x) & 0xff000000UL) >> 24)))

typedef struct { uint32_t addr; } ip4_addr_t;

/* Minimal aton: "a.b.c.d" -> network-order addr. Returns 1 on success. */
static inline int ip4addr_aton(const char *s, ip4_addr_t *out)
{
    unsigned a, b, c, d;
    if (!s || sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return 0;
    if (a > 255 || b > 255 || c > 255 || d > 255) return 0;
    out->addr = htonl((a << 24) | (b << 16) | (c << 8) | d);
    return 1;
}
