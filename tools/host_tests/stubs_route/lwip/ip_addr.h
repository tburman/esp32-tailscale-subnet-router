/* Minimal ip_addr_t (IPv4 only) for the host build. */
#ifndef STUB_LWIP_IP_ADDR_H
#define STUB_LWIP_IP_ADDR_H

#include "lwip/ip4_addr.h"

#define IPADDR_TYPE_V4 0

typedef struct ip_addr {
    ip4_addr_t ip4;
    uint8_t    type;
} ip_addr_t;

static inline bool IP_IS_V4(const ip_addr_t *a) { return a->type == IPADDR_TYPE_V4; }
#define ip_2_ip4(a) (&((a)->ip4))
#define IP_SET_TYPE_VAL(a, t) ((a).type = (t))
static inline bool ip_addr_isany(const ip_addr_t *a) { return a == NULL || a->ip4.addr == 0; }
static inline bool ip_addr_isany_val(ip_addr_t a) { return a.ip4.addr == 0; }

#endif
