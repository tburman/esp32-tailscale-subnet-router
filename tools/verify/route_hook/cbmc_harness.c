/* Model check of the packet routing in main/lwip_route_hook.c.
 *
 * The real source is included, so every decision is the firmware's own. The
 * platform around it (interfaces, resolvers, DHCP, peer and route tables,
 * settings) is an arbitrary input within the limits world() states. lwIP's own
 * ip4_route() is modelled below line by line, because what our hook
 * leaves undecided is decided there.
 *
 * Each PROP is one run (see ../run.sh). "AP client" is a packet forwarded from
 * the AP; "leaves" means it goes out through the uplink, unencrypted.
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lwip/netif.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/ip4.h"
#include "microlink.h"
#include "captive_portal.h"
#include "tailscale_config.h"
#include "../verify.h"

struct netif *netif_list;
struct netif *netif_default;

int32_t  tailscale_enabled;
uint32_t tailscale_exit_node_ip;
int32_t  tailscale_lan_bypass;
int32_t  tailscale_accept_routes;
int32_t  tailscale_snat_subnet_routes;
tailscale_accepted_route_t tailscale_accepted_routes[TAILSCALE_ACCEPTED_ROUTES_MAX];
int      tailscale_accepted_routes_count;

/* One value per packet: the hook, lwIP and the guard run back to back in the
 * TCP/IP thread. A window that closes in between is out of the model. */
static bool s_window;
bool captive_portal_bypass_active(void) { return s_window; }
bool tailscale_is_connected(void) { return nondet_bool(); }
bool tailscale_exit_server_active(void) { return false; }
struct microlink_s *tailscale_get_microlink(void) { return NULL; }
bool tailscale_lifecycle_try_acquire(void) { return false; }
void tailscale_lifecycle_release(void) { }
uint32_t tailscale_lifecycle_generation(void) { return 0; }

/* One arbitrary address stands for the tunnel's own peer table. */
static uint32_t s_wg_peer;
bool microlink_wg_has_peer_ip(struct netif *wg_netif, uint32_t ip_nbo)
{
    (void)wg_netif;
    return ip_nbo != 0 && ip_nbo == s_wg_peer;
}

static ip_addr_t s_dns[DNS_MAX_SERVERS];
const ip_addr_t *dns_getserver(u8_t i) { return i < DNS_MAX_SERVERS ? &s_dns[i] : NULL; }

/* ip4_route_src_hook() of ESP-IDF: an interface that owns the source. */
struct netif *__real_ip4_route_src_hook(const ip4_addr_t *src, const ip4_addr_t *dest)
{
    (void)dest;
    if (src == NULL || src->addr == 0) return NULL;
    for (struct netif *n = netif_list; n; n = n->next)
        if (netif_is_up(n) && netif_is_link_up(n) && n->ip_addr.addr != 0 &&
            n->ip_addr.addr == src->addr) return n;
    return NULL;
}
err_t __real_ip_napt_forward(struct pbuf *p, struct ip_hdr *iphdr,
                            struct netif *inp, struct netif *outp)
{
    (void)p; (void)iphdr; (void)inp; (void)outp;
    return ERR_OK;
}

/* route_explain() reports through snprintf. Keep the interface number from
 * name_netif()'s "%c%c%d" and drop the prose. */
#define NO_ROUTE (-1)
static char s_label[8];
static int  s_label_num;
static int h_snprintf(char *buf, size_t size, const char *fmt, ...)
{
    (void)size;
    if (buf != s_label) return 0;
    if (fmt[0] == 'n') { s_label_num = NO_ROUTE; return 0; }
    va_list ap;
    va_start(ap, fmt);
    (void)va_arg(ap, int);
    (void)va_arg(ap, int);
    s_label_num = (uint8_t)va_arg(ap, int);   /* cbmc leaves a u8 argument unpromoted */
    va_end(ap);
    return 0;
}
#define snprintf h_snprintf
#include "main/lwip_route_hook.c"
#undef snprintf

/* ── the world ────────────────────────────────────────────────────── */

static struct netif s_wg, s_ap, s_sta;
static struct dhcp  s_dhcp;

static uint32_t any_mask(void)
{
    uint8_t plen = nondet_u8();
    ASSUME(plen >= 1 && plen <= 32);
    return 0xFFFFFFFFu << (32 - plen);
}

#if PROP >= 11
#define ROUTES TAILSCALE_ACCEPTED_ROUTES_MAX
#define PEERS  CONFIG_ML_MAX_PEERS
#else
#define ROUTES 2
#define PEERS  2
#endif

static void world(void)
{
    s_wg.name[0] = 'w';  s_wg.name[1] = 'g';  s_wg.num = 0;
    s_ap.name[0] = 'a';  s_ap.name[1] = 'p';  s_ap.num = 1;
    s_sta.name[0] = 's'; s_sta.name[1] = 't'; s_sta.num = 2;

    /* Tunnel: 100.64.0.0/10, may be missing an address or be down. */
    s_wg.ip_addr.addr = nondet_u32();
    ASSUME(s_wg.ip_addr.addr == 0 || ip_in_cgnat(lwip_ntohl(s_wg.ip_addr.addr)));
    s_wg.netmask.addr = lwip_htonl(TAILSCALE_CGNAT_MASK);
    s_wg.flags = nondet_bool() ? NETIF_FLAG_UP | NETIF_FLAG_LINK_UP : 0;

    /* AP: up, on a private network. */
    s_ap.ip_addr.addr = nondet_u32();
    ASSUME(ip_is_rfc1918(lwip_ntohl(s_ap.ip_addr.addr)));
    uint32_t ap_mask = any_mask();
    ASSUME(ap_mask >= 0xFFFF0000u);
    s_ap.netmask.addr = lwip_htonl(ap_mask);
    s_ap.flags = NETIF_FLAG_UP | NETIF_FLAG_LINK_UP | NETIF_FLAG_BROADCAST;

    /* Uplink: any address, any prefix, up or down. */
    s_sta.ip_addr.addr = nondet_u32();
    s_sta.netmask.addr = lwip_htonl(any_mask());
    s_sta.gw.addr = nondet_u32();
    s_sta.flags = (nondet_bool() ? NETIF_FLAG_UP : 0) | (nondet_bool() ? NETIF_FLAG_LINK_UP : 0) |
                  NETIF_FLAG_BROADCAST;
    s_sta.dhcp = nondet_bool() ? &s_dhcp : NULL;
    ASSUME(s_sta.ip_addr.addr != s_ap.ip_addr.addr);
    ASSUME(s_sta.ip_addr.addr == 0 || s_sta.ip_addr.addr != s_wg.ip_addr.addr);

    /* Any order, with or without the tunnel interface. */
    struct netif *a = &s_ap, *b = &s_sta;
    if (nondet_bool()) { a = &s_sta; b = &s_ap; }
    a->next = b;
    b->next = NULL;
    netif_list = a;
    uint8_t pos = nondet_u8();
    if (pos == 0)      { s_wg.next = a; netif_list = &s_wg; }
    else if (pos == 1) { a->next = &s_wg; s_wg.next = b; }
    else if (pos == 2) { b->next = &s_wg; s_wg.next = NULL; }
    netif_default = (pos <= 2 && nondet_bool()) ? &s_wg : &s_sta;

    s_dhcp.server_ip_addr.u_addr.ip4.addr = nondet_u32();
    for (int i = 0; i < DNS_MAX_SERVERS; i++) s_dns[i].u_addr.ip4.addr = nondet_u32();

    s_window                = nondet_bool();
    tailscale_enabled       = 1;
    tailscale_exit_node_ip  = nondet_u32();
    tailscale_lan_bypass    = nondet_bool();
    tailscale_accept_routes = nondet_bool();

    /* The tables as publish_routes_cb() leaves them. All that a decision sees of
     * a table is "some entry matches" and "the table is empty" (PROP 11 and 12
     * prove that at full size), so two entries cover every case. */
    tailscale_accepted_routes_count = nondet_u8();
    ASSUME(tailscale_accepted_routes_count <= ROUTES);
    for (int i = 0; i < ROUTES; i++) {
        tailscale_accepted_routes[i].network    = nondet_u32();
        tailscale_accepted_routes[i].prefix_len = nondet_u8();
    }
    s_peer_ip_count = nondet_u8();
    ASSUME(s_peer_ip_count <= PEERS);
    for (int i = 0; i < PEERS; i++) s_peer_ips[i] = nondet_u32();
    s_wg_peer = nondet_u32();
}

/* ip4_route() of ESP-IDF's lwIP, for a unicast destination. */
struct netif *ip4_route(const ip4_addr_t *dest)
{
    ip4_addr_t d = *dest;
    for (struct netif *n = netif_list; n; n = n->next) {
        if (!netif_is_up(n) || !netif_is_link_up(n) || n->ip_addr.addr == 0) continue;
        if (ip4_addr_netcmp(&d, &n->ip_addr, &n->netmask)) return n;
        if (!(n->flags & NETIF_FLAG_BROADCAST) && d.addr == n->gw.addr) return n;
    }
    struct netif *n = __wrap_ip4_route_src_hook(NULL, &d);
    if (n) return n;
    if (!netif_default || !netif_is_up(netif_default) || !netif_is_link_up(netif_default) ||
        netif_default->ip_addr.addr == 0) return NULL;
    return netif_default;
}

/* ip4_route_src(): the hook first, then ip4_route(). Sockets that are not bound
 * pass "any" (0), not NULL, so the router's own traffic takes this path too. */
struct netif *ip4_route_src(const ip4_addr_t *src, const ip4_addr_t *dest)
{
    struct netif *n = src ? __wrap_ip4_route_src_hook(src, dest) : NULL;
    return n ? n : ip4_route(dest);
}
static struct netif *lwip_route_src(uint32_t src_hbo, uint32_t dst_hbo)
{
    ip4_addr_t s = { lwip_htonl(src_hbo) }, d = { lwip_htonl(dst_hbo) };
    return ip4_route_src(&s, &d);
}

static bool guard_drops(uint32_t dst_hbo, struct netif *out)
{
    struct ip_hdr h;
    memset(&h, 0, sizeof h);
    h.dest.addr = lwip_htonl(dst_hbo);
    h._proto = nondet_u8();
    return __wrap_ip_napt_forward(NULL, &h, &s_ap, out) != ERR_OK;
}

/* Where a packet from an AP client ends up: NULL = dropped. */
static struct netif *forward(uint32_t src, uint32_t dst)
{
    struct netif *out = lwip_route_src(src, dst);
    return out && guard_drops(dst, out) ? NULL : out;
}

static uint32_t any_client(void)
{
    uint32_t src = nondet_u32();
    ASSUME(((src ^ lwip_ntohl(s_ap.ip_addr.addr)) & lwip_ntohl(s_ap.netmask.addr)) == 0);
    ASSUME(!ip_is_own(src));
    return src;
}

static uint32_t any_dest(void)
{
    uint32_t dst = nondet_u32();
    ASSUME(dst >= 0x01000000u && dst < 0xE0000000u && (dst >> 24) != 127);
    ASSUME(!ip_is_own(dst));
    return dst;
}

static bool published_peer(uint32_t dst)
{
    for (int i = 0; i < s_peer_ip_count; i++)
        if (s_peer_ips[i] == lwip_htonl(dst)) return true;
    return false;
}

/* ── properties ───────────────────────────────────────────────────── */

int main(void)
{
    world();
    uint32_t dst = any_dest();

#if PROP == 1
    /* Exit node chosen, no sign-in window: public traffic of a client never
     * leaves, whatever state the tunnel is in. LAN bypass exempts only the
     * uplink's own subnet. */
    uint32_t src = any_client();
    ASSUME(tailscale_exit_node_ip != 0 && !s_window);
    ASSUME(!ip_is_rfc1918(dst) && !ip_in_cgnat(dst));
    ASSUME(!(tailscale_lan_bypass && find_onlink_netif(dst)));
    ASSERT(forward(src, dst) != &s_sta, "client traffic leaked past the exit node");

#elif PROP == 2
    /* A known tailnet peer's traffic never leaves, sign-in window or not. */
    uint32_t src = any_client();
    ASSUME(ip_in_cgnat(dst) && published_peer(dst));
    ASSERT(forward(src, dst) != &s_sta, "tailnet peer traffic leaked");

#elif PROP == 3
    /* Nor does any other 100.64/10 address, except the uplink's own. */
    uint32_t src = any_client();
    ASSUME(ip_in_cgnat(dst) && !s_window && !find_onlink_netif(dst));
    for (int i = 0; i < DNS_MAX_SERVERS; i++)
        ASSUME(s_dns[i].u_addr.ip4.addr != lwip_htonl(dst));
    ASSUME(s_dhcp.server_ip_addr.u_addr.ip4.addr != lwip_htonl(dst));
    ASSERT(forward(src, dst) != &s_sta, "tailnet range leaked");

#elif PROP == 4
    /* Nor does a home subnet a peer advertises. The client library drops
     * advertised routes inside 100.64/10. */
    uint32_t src = any_client();
    ASSUME(!ip_in_cgnat(dst) && !s_window && find_accepted_route(dst));
    ASSERT(forward(src, dst) != &s_sta, "home subnet traffic leaked");

#elif PROP == 5
    /* Sign-in window: a packet that is neither for a peer nor for an advertised
     * subnet stays out of the tunnel and is not dropped. */
    uint32_t src = any_client();
    ASSUME(s_window && find_sta_netif() && s_sta.ip_addr.addr != 0);
    ASSUME(!find_accepted_route(dst) && !(ip_in_cgnat(dst) && is_tailnet_peer(dst)));
    struct netif *out = forward(src, dst);
    ASSERT(out == &s_sta || out == &s_ap, "sign-in page unreachable");

#elif PROP == 6
    /* The hook never picks the uplink for a packet the guard then drops: the
     * two must agree, or a destination silently stops working. */
    uint32_t src = any_client();
    ip4_addr_t s = { lwip_htonl(src) }, d = { lwip_htonl(dst) };
    ASSUME(__wrap_ip4_route_src_hook(&s, &d) == &s_sta);
    ASSERT(!guard_drops(dst, &s_sta), "hook and guard disagree");

#elif PROP == 7
    /* The route lookup on the diagnostics page tells the truth for a client. */
    uint32_t src = any_client();
    char why[8];
    route_explain(src, dst, s_label, sizeof s_label, why, sizeof why);
    struct netif *out = forward(src, dst);
    ASSERT(s_label_num == (out ? out->num : NO_ROUTE), "lookup page shows another route");

#elif PROP == 8
    /* ... and for the router itself, with or without a source address. */
    uint32_t src = nondet_u32();
    ASSUME(ip_is_own(src));
    char why[8];
    route_explain(src, dst, s_label, sizeof s_label, why, sizeof why);
    struct netif *out = lwip_route_src(src, dst);
    ASSERT(s_label_num == (out ? out->num : NO_ROUTE), "lookup page shows another route");

#elif PROP == 9
    /* The router's own public traffic (control plane, relays, the tunnel's own
     * packets) never goes into the tunnel it keeps alive. */
    ASSUME(tailscale_exit_node_ip != 0 && find_sta_netif() && s_sta.ip_addr.addr != 0);
    ASSUME(!ip_is_rfc1918(dst) && !ip_in_cgnat(dst));
    ASSERT(lwip_route_src(0, dst) != &s_wg, "the tunnel would carry itself");

#elif PROP == 10
    /* The uplink's resolvers stay reachable for the router itself: without them
     * the control plane's name no longer resolves. */
    ASSUME(find_sta_netif() && s_sta.ip_addr.addr != 0);
    ASSUME(s_dns[0].u_addr.ip4.addr == lwip_htonl(dst));
    ASSUME(!(ip_in_cgnat(dst) && is_tailnet_peer(dst)));
    /* The supervisor takes the default route back within 2 s. */
    ASSUME(tailscale_exit_node_ip != 0 || netif_default != &s_wg);
    ASSERT(lwip_route_src(0, dst) != &s_wg, "the uplink's resolver is looked for in the tunnel");

#elif PROP == 11
    /* find_accepted_route() finds a route exactly when a legal entry covers the
     * address, and only reads inside the table (bounds checks are on). */
    const tailscale_accepted_route_t *hit = find_accepted_route(dst);
    uint8_t k = nondet_u8();
    ASSUME(k < tailscale_accepted_routes_count);
    const tailscale_accepted_route_t *e = &tailscale_accepted_routes[k];
    bool covers = tailscale_accept_routes && e->prefix_len >= 1 && e->prefix_len <= 32 &&
                  ((dst ^ e->network) >> (32 - e->prefix_len)) == 0;
    ASSERT(!covers || hit, "a matching route was missed");
    ASSERT(hit != e || covers, "a route that does not cover the address was used");

#elif PROP == 12
    /* is_tailnet_peer() says yes exactly for a listed peer, a peer of the
     * tunnel, or when nothing is known yet. */
    bool yes = is_tailnet_peer(dst);
    bool tunnel = find_wg_netif() && s_wg_peer == lwip_htonl(dst);
    bool unknown = !find_wg_netif() && s_peer_ip_count == 0;
    ASSERT(yes == (published_peer(dst) || tunnel || unknown), "wrong peer verdict");
#else
#error "define PROP"
#endif

    REACHED();
    return 0;
}
