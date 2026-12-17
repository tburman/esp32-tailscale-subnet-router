/* Minimal DNS resolver table for the host build. */
#ifndef STUB_LWIP_DNS_H
#define STUB_LWIP_DNS_H

#include "lwip/ip_addr.h"

#define DNS_MAX_SERVERS 2

const ip_addr_t *dns_getserver(u8_t num);

#endif
