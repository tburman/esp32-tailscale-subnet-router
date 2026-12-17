/* Minimal IPv4 address type and helpers for the host build. */
#ifndef STUB_LWIP_IP4_ADDR_H
#define STUB_LWIP_IP4_ADDR_H

#include "lwip/arch.h"

typedef struct ip4_addr {
    uint32_t addr;
} ip4_addr_t;

#define IP4_ADDR(ipaddr, a, b, c, d) \
    ((ipaddr)->addr = ((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | \
                      ((uint32_t)(c) << 8) | (uint32_t)(d))

/* The device is little-endian; keep the same storage convention as lwIP so
 * that addresses in the code are network byte order and *_hbo conversions
 * behave exactly as on the target. */
static inline uint32_t lwip_htonl(uint32_t x)
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return x;
#else
    return __builtin_bswap32(x);
#endif
}
#define lwip_ntohl(x) lwip_htonl(x)

static inline bool ip4_addr_isany_val(ip4_addr_t a) { return a.addr == 0; }
static inline bool ip4_addr_cmp(const ip4_addr_t *a, const ip4_addr_t *b) { return a->addr == b->addr; }
static inline uint32_t ip4_addr_get_u32(const ip4_addr_t *a) { return a->addr; }
static inline void ip4_addr_set_u32(ip4_addr_t *a, uint32_t v) { a->addr = v; }

#endif
