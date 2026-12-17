/* Minimal DHCP client state for the host build. */
#ifndef STUB_LWIP_DHCP_H
#define STUB_LWIP_DHCP_H

#include "lwip/ip_addr.h"

struct dhcp {
    ip_addr_t server_ip_addr;
};

#endif
