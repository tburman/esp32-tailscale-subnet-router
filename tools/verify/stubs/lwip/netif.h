/* Host stub of lwIP's netif.h.
 *
 * Only the fields the firmware touches are present, with lwIP's own
 * layout for them. netif_list / netif_default are plain globals here
 * instead of lwIP's macros, which the harness assigns directly.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"
#include "lwip/err.h"
#include "lwip/ip_addr.h"
#include "lwip/dhcp.h"

struct pbuf;

#define NETIF_NAMESIZE 6

struct netif {
    struct netif *next;
    ip4_addr_t ip_addr;
    ip4_addr_t netmask;
    ip4_addr_t gw;
    u8_t  num;
    char  name[NETIF_NAMESIZE];
    u8_t  napt;          /* esp-lwip extension: NAPT on this interface */
    u16_t mtu;
    u8_t  flags;
    struct dhcp *dhcp;
    err_t (*input)(struct pbuf *p, struct netif *inp);
    err_t (*output)(struct netif *netif, struct pbuf *p, const ip4_addr_t *ipaddr);
};

/* Flags (lwIP's values) */
#define NETIF_FLAG_UP        0x01U
#define NETIF_FLAG_BROADCAST 0x02U
#define NETIF_FLAG_LINK_UP   0x04U
#define NETIF_FLAG_ETHARP    0x08U
#define NETIF_FLAG_DHCP      0x10U

#define netif_is_up(n)      (((n)->flags & NETIF_FLAG_UP) != 0)
#define netif_is_link_up(n) (((n)->flags & NETIF_FLAG_LINK_UP) != 0)
#define netif_set_up(n)     do { (n)->flags |= NETIF_FLAG_UP; } while (0)
#define netif_set_link_up(n) do { (n)->flags |= NETIF_FLAG_LINK_UP; } while (0)

#define netif_ip4_addr(netif)    (&((netif)->ip_addr))
#define netif_ip4_netmask(netif) (&((netif)->netmask))
#define netif_ip4_gw(netif)      (&((netif)->gw))

extern struct netif *netif_list;
extern struct netif *netif_default;

void netif_set_default(struct netif *netif);
