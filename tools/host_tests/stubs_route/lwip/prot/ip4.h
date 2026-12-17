/* Minimal IPv4 header for the host build: only dest and protocol are read. */
#ifndef STUB_LWIP_PROT_IP4_H
#define STUB_LWIP_PROT_IP4_H

#include "lwip/ip4_addr.h"

struct ip_hdr {
    u8_t      _v_hl;
    u8_t      _tos;
    u16_t     _len;
    u16_t     _id;
    u16_t     _offset;
    u8_t      _ttl;
    u8_t      _proto;
    u16_t     _chksum;
    ip4_addr_t src;
    ip4_addr_t dest;
};

#define IPH_PROTO(iphdr) ((iphdr)->_proto)

#endif
