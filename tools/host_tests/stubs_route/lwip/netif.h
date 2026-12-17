/* Minimal struct netif for the host build: the fields the route hook reads. */
#ifndef STUB_LWIP_NETIF_H
#define STUB_LWIP_NETIF_H

#include "lwip/ip_addr.h"

struct dhcp;

struct netif {
    struct netif *next;
    char          name[2];
    uint8_t       num;
    uint8_t       napt;
    uint8_t       up;       /* netif_is_up() */
    uint8_t       link_up;  /* netif_is_link_up() */
    ip4_addr_t    ip4_addr;
    ip4_addr_t    netmask;
    ip4_addr_t    gw;
    struct dhcp  *dhcp;
};

extern struct netif *netif_list;
extern struct netif *netif_default;

static inline const ip4_addr_t *netif_ip4_addr(const struct netif *n) { return &n->ip4_addr; }
static inline const ip4_addr_t *netif_ip4_netmask(const struct netif *n) { return &n->netmask; }
static inline bool netif_is_up(const struct netif *n) { return n->up != 0; }
static inline bool netif_is_link_up(const struct netif *n) { return n->link_up != 0; }
#define netif_dhcp_data(n) ((struct dhcp *)(n)->dhcp)

void netif_set_default(struct netif *n);

#endif
