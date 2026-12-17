/* Property tests for the route-arithmetic parts of main/lwip_route_hook.c.
 * Run: tools/host_tests/run.sh
 *
 * lwip_route_hook.c is compiled into this test, with lwIP, ESP-IDF and
 * FreeRTOS replaced by tools/host_tests/stubs_route/. That keeps the tested
 * code identical to the device's: the same prefix arithmetic, the same
 * netif scans, the same decision tree. Only the OS and the network stack
 * underneath are fake.
 *
 * ROUTE_LEVEL lets an older revision of the file be compiled with the same
 * test, so a property can be shown to catch its bug (see the task report):
 *   0  before a98fb1e (wg netif found by a CGNAT address)
 *   1  before d2b171a (lan-bypass prefix scan has no up/link-up test)
 *   2  before 16b83a1 (CGNAT destinations always go to the tunnel)
 *   3  HEAD (default)
 *
 * The properties that need the full decision tree are only built at 3: the
 * older revisions do not have uplink_forbidden() / cgnat_local_exception().
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lwip/netif.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "lwip/tcpip.h"
#include "lwip/pbuf.h"
#include "lwip/ip4.h"
#include "lwip/prot/ip4.h"
#include "ping/ping_sock.h"
#include "microlink.h"
#include "tailscale_config.h"
#include "prop.h"

#ifndef ROUTE_LEVEL
#define ROUTE_LEVEL 3
#endif

/* ───────────────── Device globals the source reads ───────────────── */

struct netif *netif_list = NULL;
struct netif *netif_default = NULL;

uint32_t tailscale_exit_node_ip = 0;
int32_t  tailscale_enabled = 0;
int32_t  tailscale_lan_bypass = 0;
int32_t  tailscale_accept_routes = 0;
int32_t  tailscale_snat_subnet_routes = 0;
tailscale_accepted_route_t tailscale_accepted_routes[TAILSCALE_ACCEPTED_ROUTES_MAX];
int      tailscale_accepted_routes_count = 0;

/* ───────────────── Test-controlled environment ───────────────── */

static bool       g_captive_active;
static ip_addr_t  g_dns[DNS_MAX_SERVERS];
static struct dhcp g_dhcp;
static uint32_t   g_wg_peer_ips[8];
static int        g_wg_peer_ip_count;
static struct netif *g_real_result;   /* what __real_ip4_route_src_hook answers */

/* ───────────────── Platform stubs ───────────────── */

uint32_t esp_log_timestamp(void) { return 0; }

void route_stub_log(const char *tag, const char *fmt, ...)
{
    if (getenv("ROUTE_STUB_LOG") == NULL) return;
    va_list ap;
    va_start(ap, fmt);
    printf("[%s] ", tag);
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

int64_t esp_timer_get_time(void) { return 0; }

const ip_addr_t *dns_getserver(u8_t num)
{
    return num < DNS_MAX_SERVERS ? &g_dns[num] : NULL;
}

bool captive_portal_bypass_active(void) { return g_captive_active; }

struct microlink_s *tailscale_get_microlink(void) { return NULL; }
bool tailscale_is_connected(void) { return false; }
bool tailscale_lifecycle_try_acquire(void) { return false; }
void tailscale_lifecycle_release(void) { }
uint32_t tailscale_lifecycle_generation(void) { return 0; }
bool tailscale_exit_server_active(void) { return false; }

bool microlink_wg_has_peer_ip(struct netif *wg, uint32_t ip_nbo)
{
    (void)wg;
    for (int i = 0; i < g_wg_peer_ip_count; i++)
        if (g_wg_peer_ips[i] == ip_nbo) return true;
    return false;
}
int microlink_get_peer_count(microlink_t *ml) { (void)ml; return 0; }
esp_err_t microlink_get_peer_info(microlink_t *ml, int i, microlink_peer_info_t *out)
{
    (void)ml; (void)i; (void)out;
    return ESP_FAIL;
}
esp_err_t microlink_pin_wg_output_netif(microlink_t *ml, struct netif *out)
{
    (void)ml; (void)out;
    return ESP_OK;
}

void netif_set_default(struct netif *n) { netif_default = n; }

void vTaskDelay(TickType_t ticks) { (void)ticks; }

SemaphoreHandle_t xSemaphoreCreateBinary(void)
{
    static int dummy;
    return &dummy;
}
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t wait) { (void)s; (void)wait; return pdTRUE; }
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) { (void)s; return pdTRUE; }
void vSemaphoreDelete(SemaphoreHandle_t s) { (void)s; }

BaseType_t xTaskCreateWithCaps(TaskFunction_t fn, const char *name, uint32_t stack,
                              void *arg, UBaseType_t prio, TaskHandle_t *handle, uint32_t caps)
{
    (void)fn; (void)name; (void)stack; (void)arg; (void)prio; (void)handle; (void)caps;
    return pdTRUE;
}
void vTaskDeleteWithCaps(TaskHandle_t t) { (void)t; }

err_t tcpip_callback_wait(tcpip_callback_fn fn, void *ctx)
{
    fn(ctx);
    return ERR_OK;
}
struct tcpip_callback_msg *tcpip_callbackmsg_new(tcpip_callback_fn fn, void *ctx)
{
    struct tcpip_callback_msg *m = malloc(sizeof *m);
    if (m) { m->fn = fn; m->ctx = ctx; }
    return m;
}
void tcpip_callbackmsg_delete(struct tcpip_callback_msg *m) { free(m); }
err_t tcpip_callbackmsg_trycallback(struct tcpip_callback_msg *m)
{
    m->fn(m->ctx);
    return ERR_OK;
}

esp_err_t esp_ping_new_session(const esp_ping_config_t *cfg, const esp_ping_callbacks_t *cbs,
                               esp_ping_handle_t *hdl)
{
    (void)cfg; (void)cbs;
    static int dummy;
    *hdl = &dummy;
    return ESP_OK;
}
esp_err_t esp_ping_start(esp_ping_handle_t hdl) { (void)hdl; return ESP_OK; }
esp_err_t esp_ping_stop(esp_ping_handle_t hdl) { (void)hdl; return ESP_OK; }
esp_err_t esp_ping_delete_session(esp_ping_handle_t hdl) { (void)hdl; return ESP_OK; }

/* ip4_route(): the first usable netif whose prefix holds dest, else the
 * default route if that is usable. */
struct netif *ip4_route(const ip4_addr_t *dest)
{
    for (struct netif *n = netif_list; n; n = n->next) {
        if (n->up && n->link_up && n->ip4_addr.addr != 0 &&
            ((n->ip4_addr.addr ^ dest->addr) & n->netmask.addr) == 0) return n;
    }
    struct netif *d = netif_default;
    return d && d->up && d->link_up && d->ip4_addr.addr != 0 ? d : NULL;
}
struct netif *__wrap_ip4_route_src_hook(const ip4_addr_t *src, const ip4_addr_t *dest);
struct netif *ip4_route_src(const ip4_addr_t *src, const ip4_addr_t *dest)
{
    struct netif *n = __wrap_ip4_route_src_hook(src, dest);
    return n ? n : ip4_route(dest);
}

/* The linker-wrapped originals: the "below the hook" stack. */
struct netif *__real_ip4_route_src_hook(const ip4_addr_t *src, const ip4_addr_t *dest)
{
    (void)src; (void)dest;
    return g_real_result;
}
err_t __real_ip_napt_forward(struct pbuf *p, struct ip_hdr *iphdr,
                            struct netif *inp, struct netif *outp)
{
    (void)p; (void)iphdr; (void)inp; (void)outp;
    return ERR_OK;
}

/* ───────────────── The code under test ───────────────── */

#include "lwip_route_hook.c"

/* ───────────────── Scenarios ───────────────── */

#define MAX_NETIFS 5

typedef struct {
    struct netif nif[MAX_NETIFS];
    int           count;
    struct netif *uplink;   /* first STA netif */
    struct netif *wg;       /* first wg netif */
} scenario_t;

static uint32_t prop_addr(prop_rng_t *r)
{
    switch (prop_u32_below(r, 8)) {
    case 0:  return 0x64400000u | prop_u32_below(r, 1u << 22);  /* 100.64/10 CGNAT */
    case 1:  return 0x0A000000u | prop_u32_below(r, 1u << 24);  /* 10/8 */
    case 2:  return 0xC0A80000u | prop_u32_below(r, 1u << 16);  /* 192.168/16 */
    case 3:  return 0xAC100000u | prop_u32_below(r, 1u << 20);  /* 172.16/12 */
    case 4:  return 0x01000000u | (prop_u32(r) & 0x00FFFFFFu);  /* public-ish */
    default: return prop_u32(r);
    }
}

static uint8_t prop_plen(prop_rng_t *r)
{
    static const uint8_t pool[] = { 8, 10, 12, 16, 22, 24, 30, 32 };
    if (prop_u32_below(r, 4) == 0) return (uint8_t)prop_u32_below(r, 33);
    return pool[prop_u32_below(r, sizeof pool)];
}

static uint32_t prefix_mask(uint8_t plen)
{
    return plen == 0 ? 0 : (plen == 32 ? 0xFFFFFFFFu : (0xFFFFFFFFu << (32 - plen)));
}

static struct netif *scenario_add(scenario_t *s, char a, char b,
                                  uint32_t addr_hbo, uint8_t plen,
                                  bool up, bool link_up)
{
    struct netif *n = &s->nif[s->count];
    memset(n, 0, sizeof *n);
    n->name[0] = a;
    n->name[1] = b;
    n->num = (uint8_t)s->count;
    n->ip4_addr.addr = lwip_htonl(addr_hbo);
    n->netmask.addr  = lwip_htonl(prefix_mask(plen));
    n->up = up;
    n->link_up = link_up;
    s->count++;
    return n;
}

/* Link the array into netif_list in creation order (the order the device's
 * scans see) and pick a default route. */
static void scenario_finish(scenario_t *s, struct netif *deflt)
{
    for (int i = 0; i < s->count; i++) s->nif[i].next = (i + 1 < s->count) ? &s->nif[i + 1] : NULL;
    netif_list = s->count ? &s->nif[0] : NULL;
    netif_default = deflt;
    s->uplink = s->wg = NULL;
    for (struct netif *n = netif_list; n; n = n->next) {
        if (!s->uplink && n->name[0] == 's' && n->name[1] == 't') s->uplink = n;
        if (!s->wg && n->name[0] == 'w' && n->name[1] == 'g') s->wg = n;
    }
}

static void prop_scenario(prop_rng_t *r, scenario_t *s)
{
    s->count = 0;
    int n = 1 + (int)prop_u32_below(r, MAX_NETIFS);
    for (int i = 0; i < n; i++) {
        char a, b;
        switch (prop_u32_below(r, 4)) {
        case 0: a = 'a'; b = 'p'; break;
        case 1: a = 's'; b = 't'; break;
        case 2: a = 'w'; b = 'g'; break;
        default: a = 'e'; b = 't'; break;
        }
        bool up = prop_bool(r);
        bool link_up = up && prop_bool(r);
        scenario_add(s, a, b, prop_addr(r), prop_plen(r), up, link_up);
    }
    scenario_finish(s, s->count ? &s->nif[prop_u32_below(r, (uint32_t)s->count)] : NULL);
}

static void prop_clear_env(void)
{
    tailscale_exit_node_ip = 0;
    tailscale_enabled = 0;
    tailscale_lan_bypass = 0;
    tailscale_accept_routes = 0;
    tailscale_snat_subnet_routes = 0;
    tailscale_accepted_routes_count = 0;
    g_captive_active = false;
    g_wg_peer_ip_count = 0;
    g_real_result = NULL;
    memset(&g_dhcp, 0, sizeof g_dhcp);
    for (int i = 0; i < DNS_MAX_SERVERS; i++) {
        IP_SET_TYPE_VAL(g_dns[i], IPADDR_TYPE_V4);
        g_dns[i].ip4.addr = 0;
    }
#if ROUTE_LEVEL == 3
    s_peer_ip_count = 0;
#endif
}

/* ───────────────── Address classification ───────────────── */

/* CGNAT and RFC 1918 never overlap, the CGNAT test is exactly 100.64.0.0/10
 * (inclusive ends), and RFC 1918 is exactly the three private blocks. */
static bool prop_addr_classes(prop_rng_t *r)
{
    uint32_t a = prop_u32(r);
    if (ip_in_cgnat(a)) prop_check(a >= 0x64400000u && a <= 0x647FFFFFu);
    prop_check(ip_in_cgnat(0x64400000u));
    prop_check(ip_in_cgnat(0x647FFFFFu));
    prop_check(!ip_in_cgnat(0x63FFFFFFu));
    prop_check(!ip_in_cgnat(0x64800000u));
#if ROUTE_LEVEL >= 2
    /* ip_is_rfc1918() exists from 16b83a1's parent (d2b171a) on. */
    prop_check(!(ip_in_cgnat(a) && ip_is_rfc1918(a)));
    prop_check(ip_is_rfc1918(0x0A000000u) && ip_is_rfc1918(0xAC100000u) &&
               ip_is_rfc1918(0xC0A80000u));
    prop_check(!ip_is_rfc1918(0x0B000000u) && !ip_is_rfc1918(0xAC200000u) &&
               !ip_is_rfc1918(0xC0A90000u));
#else
    (void)a;
#endif
    return true;
}

#if ROUTE_LEVEL >= 1
/* ───────────────── WG netif identity (a98fb1e) ───────────────── */

/* find_wg_netif() answers with the tunnel or nothing: a netif named "wg"
 * that holds an address. Never an uplink that happens to be addressed from
 * 100.64.0.0/10 (Starlink, LTE routers).
 */
static bool prop_find_wg_identity(prop_rng_t *r)
{
    scenario_t s;
    prop_clear_env();
    prop_scenario(r, &s);
    struct netif *wg = find_wg_netif();
    if (wg != NULL) {
        prop_check(netif_is_wg(wg));
        prop_check(wg->name[0] == 'w' && wg->name[1] == 'g');
        prop_check(!ip4_addr_isany_val(wg->ip4_addr));
    }
    return true;
}
#endif

#if ROUTE_LEVEL == 0
/* ───────────────── WG netif identity, before a98fb1e ───────────────── */

/* The lan-bypass prefix scan skipped "the tunnel" by looking for a
 * 100.64.0.0/10 address. With the wg netif first in the list and the uplink
 * addressed from CGNAT (Starlink, LTE), every netif holding such an address
 * -- the uplink included -- was skipped: a destination inside the uplink's
 * own prefix came back as the wg netif instead of the uplink.
 */
static bool prop_lan_bypass_cgnat_uplink(prop_rng_t *r)
{
    scenario_t s;
    prop_clear_env();
    tailscale_exit_node_ip = 0x644A0002u;
    tailscale_lan_bypass = 1;
    s.count = 0;
    scenario_add(&s, 'w', 'g', 0x644A0001u, 32, true, true);
    struct netif *uplink = scenario_add(&s, 's', 't', 0x64400000u | prop_u32_below(r, 1u << 22), 24, true, true);
    scenario_finish(&s, uplink);

    uint32_t dst = (lwip_ntohl(uplink->ip4_addr.addr) & 0xFFFFFF00u) | prop_u32_below(r, 256);
    ip4_addr_t src = { lwip_htonl(0xC0A80432u) };
    ip4_addr_t d = { lwip_htonl(dst) };
    struct netif *out = __wrap_ip4_route_src_hook(&src, &d);
    prop_check(out == uplink);
    return true;
}
#elif ROUTE_LEVEL == 1
/* ───────────────── Lan bypass before d2b171a ───────────────── */

/* The lan-bypass prefix scan returned a netif without asking whether it can
 * carry the packet. A down netif holding a stale address inside the
 * destination's prefix became a silent black hole.
 */
static bool prop_lan_bypass_down_netif(prop_rng_t *r)
{
    scenario_t s;
    prop_clear_env();
    tailscale_exit_node_ip = 0x644A0002u;
    tailscale_lan_bypass = 1;
    s.count = 0;
    scenario_add(&s, 's', 't', 0x64400000u | prop_u32_below(r, 1u << 22), 24, true, true);
    struct netif *down = scenario_add(&s, 'e', 't', prop_addr(r), prop_plen(r), true, false);
    scenario_finish(&s, s.uplink);

    uint32_t dst = (lwip_ntohl(down->ip4_addr.addr) & lwip_ntohl(down->netmask.addr)) |
                   (prop_u32(r) & ~lwip_ntohl(down->netmask.addr));
    if (ip_in_cgnat(dst)) return true;   /* step 1 answers first */
    ip4_addr_t src = { lwip_htonl(0xC0A80432u) };
    ip4_addr_t d = { lwip_htonl(dst) };
    struct netif *out = __wrap_ip4_route_src_hook(&src, &d);
    prop_check(out != down);
    return true;
}
#elif ROUTE_LEVEL == 3
/* ───────────────── On-link lookup (16b83a1 / d2b171a) ───────────────── */

/* find_onlink_netif() returns the longest matching prefix among the netifs
 * that can carry a packet (non-wg, up, link up, addressed), and nothing when
 * none matches.
 */
static bool prop_onlink_longest(prop_rng_t *r)
{
    scenario_t s;
    prop_clear_env();
    prop_scenario(r, &s);
    uint32_t dst = prop_addr(r);

    struct netif *want = NULL;
    uint32_t want_mask = 0;
    for (struct netif *n = netif_list; n; n = n->next) {
        if (netif_is_wg(n)) continue;
        if (!netif_is_up(n) || !netif_is_link_up(n)) continue;
        if (ip4_addr_isany_val(n->ip4_addr)) continue;
        uint32_t mask = lwip_ntohl(n->netmask.addr);
        if (((dst ^ lwip_ntohl(n->ip4_addr.addr)) & mask) == 0 && mask > want_mask) {
            want = n;
            want_mask = mask;
        }
    }
    struct netif *got = find_onlink_netif(dst);
    prop_check(got == want);
    if (got != NULL) {
        prop_check(!netif_is_wg(got));
        prop_check(netif_is_up(got) && netif_is_link_up(got));
        prop_check(((dst ^ lwip_ntohl(got->ip4_addr.addr)) & lwip_ntohl(got->netmask.addr)) == 0);
    }
    return true;
}
#endif

#if ROUTE_LEVEL >= 2
/* ───────────────── CGNAT must not swallow the uplink (16b83a1) ───────────────── */

/* With the tunnel present, a CGNAT destination that is the uplink's DNS
 * resolver or DHCP server never comes back as the tunnel, while a known
 * tailnet peer still does.
 */
static bool prop_cgnat_uplink_exception(prop_rng_t *r)
{
    scenario_t s;
    prop_clear_env();
    s.count = 0;
    /* wg first: a scan that mistakes a CGNAT address for the tunnel sees it. */
    struct netif *wg = scenario_add(&s, 'w', 'g', 0x644A0001u, 32, true, true);
    uint32_t uplink_addr = 0x64400000u | prop_u32_below(r, 1u << 22);
    /* A /10 uplink covers every CGNAT address; the narrower ones leave the
     * resolver and the DHCP server off-link, where only the exception finds them. */
    static const uint8_t plens[] = { 10, 24, 32 };
    struct netif *uplink = scenario_add(&s, 's', 't', uplink_addr,
                                        plens[prop_u32_below(r, 3)], true, true);
    uplink->dhcp = &g_dhcp;
    scenario_finish(&s, uplink);

    uint32_t dns_srv = 0x64400000u | prop_u32_below(r, 1u << 22);
    g_dns[0].ip4.addr = lwip_htonl(dns_srv);
    uint32_t dhcp_srv = 0x64400000u | prop_u32_below(r, 1u << 22);
    g_dhcp.server_ip_addr.ip4.addr = lwip_htonl(dhcp_srv);
    IP_SET_TYPE_VAL(g_dhcp.server_ip_addr, IPADDR_TYPE_V4);

    ip4_addr_t src = { lwip_htonl(0xC0A80432u) };   /* forwarded AP client */
    ip4_addr_t d;

    d.addr = lwip_htonl(dns_srv);
    prop_check(!netif_is_wg(__wrap_ip4_route_src_hook(&src, &d)));
    d.addr = lwip_htonl(dhcp_srv);
    prop_check(!netif_is_wg(__wrap_ip4_route_src_hook(&src, &d)));

    /* A tailnet peer keeps going into the tunnel even inside the uplink's
     * 100.64/10 prefix. */
    uint32_t peer = 0x64400000u | prop_u32_below(r, 1u << 22);
    g_wg_peer_ips[g_wg_peer_ip_count++] = lwip_htonl(peer);
    d.addr = lwip_htonl(peer);
    prop_check(__wrap_ip4_route_src_hook(&src, &d) == wg);
    return true;
}
#endif

#if ROUTE_LEVEL >= 2
/* ───────────────── Lan bypass never returns a dead netif (d2b171a) ───────────────── */

/* In exit-node + lan-bypass mode, for a private destination and a forwarded
 * source, whatever the hook returns is a netif that can carry the packet:
 * up and link up. (__real answers nothing, so any netif came from the hook.)
 */
static bool prop_lan_bypass_never_down(prop_rng_t *r)
{
    scenario_t s;
    prop_clear_env();
    tailscale_enabled = 1;
    tailscale_exit_node_ip = 0x644A0002u;
    tailscale_lan_bypass = 1;
    prop_scenario(r, &s);

    ip4_addr_t src = { lwip_htonl(0xC0A80432u) };
    for (struct netif *n = netif_list; n; n = n->next)
        if (ip4_addr_cmp(&src, &n->ip4_addr)) return true;   /* not a foreign src */

    /* A private destination, half the time drawn from a netif's own prefix
     * so the lan-bypass prefix scan is reached often. */
    uint32_t dst;
    if (s.count && prop_bool(r)) {
        struct netif *n = &s.nif[prop_u32_below(r, (uint32_t)s.count)];
        uint32_t mask = lwip_ntohl(n->netmask.addr);
        dst = (lwip_ntohl(n->ip4_addr.addr) & mask) | (prop_u32(r) & ~mask);
    } else {
        dst = prop_addr(r);
    }
    if (ip_in_cgnat(dst) || !ip_is_rfc1918(dst)) return true;   /* other paths */

    ip4_addr_t d = { lwip_htonl(dst) };
    struct netif *out = __wrap_ip4_route_src_hook(&src, &d);
    if (out != NULL) {
        prop_check(netif_is_up(out));
        prop_check(netif_is_link_up(out));
    }
    return true;
}
#endif

#if ROUTE_LEVEL == 3
/* ───────────────── Exit node fails closed ───────────────── */

/* Where lwIP sends a packet from an AP client: the hook's answer, else (as
 * ip4_route() does) the first usable netif whose prefix holds dst, else the
 * default route. True if it then leaves through the uplink unencrypted. */
static bool client_packet_leaves_by_uplink(uint32_t src_hbo, uint32_t dst_hbo, struct netif *ap)
{
    ip4_addr_t src = { lwip_htonl(src_hbo) };
    ip4_addr_t dst = { lwip_htonl(dst_hbo) };
    struct netif *out = ip4_route_src(&src, &dst);
    if (!netif_is_sta(out)) return false;

    struct ip_hdr h;
    memset(&h, 0, sizeof h);
    h.src.addr = src.addr;
    h.dest.addr = dst.addr;
    h._proto = 17;   /* UDP */
    return __wrap_ip_napt_forward(NULL, &h, ap, out) == ERR_OK;
}

static bool on_uplink_subnet(const struct netif *uplink, uint32_t dst_hbo)
{
    return ((lwip_ntohl(uplink->ip4_addr.addr) ^ dst_hbo) & lwip_ntohl(uplink->netmask.addr)) == 0;
}

/* The tunnel may be missing, addressless or up, and the default route may
 * still point at the uplink. Whatever the state, a client's packet that
 * belongs in the tunnel never leaves through the uplink:
 *   - to a known tailnet peer, sign-in window open or not;
 *   - to an accepted route, unless the window is open and dst is on-link;
 *   - with an exit node, to any public address, unless the window is open or
 *   LAN bypass covers the uplink's own subnet.
 * And nothing else is dropped: without exit node, route or CGNAT in play the
 * packet does leave (a firewall that blocks everything would pass the above). */
static bool prop_exit_node_fails_closed(prop_rng_t *r)
{
    const uint32_t client = 0xC0A80432u;   /* 192.168.4.50 */
    scenario_t s;
    prop_clear_env();
    s.count = 0;
    struct netif *ap = scenario_add(&s, 'a', 'p', 0xC0A80401u, 24, true, true);
    static const uint8_t plens[] = { 10, 16, 22, 24, 32 };
    struct netif *uplink = scenario_add(&s, 's', 't', prop_addr(r),
                                        plens[prop_u32_below(r, 5)], true, true);
    uplink->dhcp = &g_dhcp;
    uint32_t tunnel = prop_u32_below(r, 3);   /* 0 missing, 1 no address yet, 2 up */
    struct netif *wg = NULL;
    if (tunnel > 0) wg = scenario_add(&s, 'w', 'g', tunnel == 2 ? 0x644A0001u : 0, 32, true, true);
    scenario_finish(&s, tunnel == 2 && prop_bool(r) ? wg : uplink);

    tailscale_enabled = prop_u32_below(r, 8) != 0;
    tailscale_exit_node_ip = prop_bool(r) ? 0x644A0002u : 0;
    tailscale_lan_bypass = prop_bool(r);
    g_captive_active = prop_u32_below(r, 4) == 0;

    uint32_t peer = 0x64400000u | prop_u32_below(r, 1u << 22);
    s_peer_ips[0] = lwip_htonl(peer);
    s_peer_ip_count = 1;
    tailscale_accept_routes = prop_bool(r);
    tailscale_accepted_routes_count = 1;
    tailscale_accepted_routes[0].network = prop_addr(r);
    tailscale_accepted_routes[0].prefix_len = (uint8_t)(8 + prop_u32_below(r, 25));
    uint32_t route_net = tailscale_accepted_routes[0].network;
    uint32_t route_mask = prefix_mask(tailscale_accepted_routes[0].prefix_len);

    uint32_t dst;
    switch (prop_u32_below(r, 4)) {
    case 0:  dst = peer; break;
    case 1:  dst = (route_net & route_mask) | (prop_u32(r) & ~route_mask); break;
    case 2:  dst = lwip_ntohl(uplink->ip4_addr.addr) ^ prop_u32_below(r, 1024); break;
    default: dst = prop_addr(r); break;
    }
    if (dst >= 0xE0000000u || dst == 0 || (dst & 0xFFFFFF00u) == 0xC0A80400u) return true;

    if (dst == peer && tunnel == 2) {
        /* Dropping it would be safe too, but the tunnel is there to carry it. */
        ip4_addr_t csrc = { lwip_htonl(client) }, cdst = { lwip_htonl(dst) };
        prop_check(__wrap_ip4_route_src_hook(&csrc, &cdst) == wg);
    }

    bool leaves  = client_packet_leaves_by_uplink(client, dst, ap);
    bool onlink  = on_uplink_subnet(uplink, dst);
    bool routed  = tailscale_accept_routes && ((dst ^ route_net) & route_mask) == 0;
    bool window  = g_captive_active;

    if (tailscale_enabled) {
        if (dst == peer) prop_check(!leaves);
        if (!ip_in_cgnat(dst) && routed && !(window && onlink)) prop_check(!leaves);
        if (tailscale_exit_node_ip && !ip_in_cgnat(dst) && !ip_is_rfc1918(dst) &&
            !window && !(tailscale_lan_bypass && onlink)) prop_check(!leaves);
    }
    if (!tailscale_exit_node_ip && !routed && !ip_in_cgnat(dst) && netif_default == uplink)
        prop_check(leaves);
    return true;
}

/* AP, uplink and perhaps a tunnel, with any settings. Returns an address worth
 * asking about: a peer, inside the advertised route, a resolver, or any. */
static uint32_t any_router_state(prop_rng_t *r, scenario_t *s)
{
    prop_clear_env();
    s->count = 0;
    scenario_add(s, 'a', 'p', 0xC0A80401u, 24, true, true);
    struct netif *uplink = scenario_add(s, 's', 't', prop_addr(r), prop_plen(r), true,
                                        prop_u32_below(r, 4) != 0);
    if (uplink->netmask.addr == 0) uplink->netmask.addr = lwip_htonl(0xFFFFFF00u);
    uplink->dhcp = &g_dhcp;
    uint32_t tunnel = prop_u32_below(r, 3);   /* 0 missing, 1 no address yet, 2 up */
    struct netif *wg = NULL;
    if (tunnel > 0) wg = scenario_add(s, 'w', 'g', tunnel == 2 ? 0x644A0001u : 0, 10, true, true);

    tailscale_enabled = 1;
    tailscale_exit_node_ip = prop_bool(r) ? 0x644A0002u : 0;
    tailscale_lan_bypass = prop_bool(r);
    tailscale_accept_routes = prop_bool(r);
    tailscale_accepted_routes_count = 1;
    tailscale_accepted_routes[0].network = prop_addr(r);
    tailscale_accepted_routes[0].prefix_len = (uint8_t)(8 + prop_u32_below(r, 25));
    g_captive_active = prop_u32_below(r, 4) == 0;
    uint32_t peer = 0x64400000u | prop_u32_below(r, 1u << 22);
    s_peer_ips[0] = lwip_htonl(peer);
    s_peer_ip_count = (int)prop_u32_below(r, 2);
    uint32_t resolver = prop_addr(r);
    g_dns[0].ip4.addr = lwip_htonl(resolver);

    /* The supervisor points the default route at the tunnel with an exit node. */
    scenario_finish(s, wg && tailscale_exit_node_ip && prop_bool(r) ? wg : uplink);

    uint32_t mask = prefix_mask(tailscale_accepted_routes[0].prefix_len);
    switch (prop_u32_below(r, 5)) {
    case 0:  return peer;
    case 1:  return (tailscale_accepted_routes[0].network & mask) | (prop_u32(r) & ~mask);
    case 2:  return resolver;
    case 3:  return lwip_ntohl(uplink->ip4_addr.addr) ^ prop_u32_below(r, 1024);
    default: return prop_addr(r);
    }
}

static bool is_unicast(uint32_t a) { return a >= 0x01000000u && a < 0xE0000000u && (a >> 24) != 127; }

/* The router's own lookups reach the uplink's resolver, also when it has a
 * private address outside the Wi-Fi's subnet and the default route is the
 * tunnel: otherwise they end at the exit node, and the control plane's name no
 * longer resolves. */
static bool prop_resolver_stays_outside_tunnel(prop_rng_t *r)
{
    scenario_t s;
    any_router_state(r, &s);
    uint32_t dst = lwip_ntohl(g_dns[0].ip4.addr);
    if (!is_unicast(dst) || !find_sta_netif()) return true;
    if (ip_in_cgnat(dst) && is_tailnet_peer(dst)) return true;

    ip4_addr_t any = { 0 }, d = { g_dns[0].ip4.addr };
    prop_check(!netif_is_wg(ip4_route_src(&any, &d)));
    return true;
}

/* The route lookup on the diagnostics page names the interface a packet really
 * takes, for an AP client and for the router itself. */
static bool prop_lookup_page_tells_the_truth(prop_rng_t *r)
{
    scenario_t s;
    uint32_t dst = any_router_state(r, &s);
    uint32_t src = prop_bool(r) ? 0xC0A80432u : 0;
    if (!is_unicast(dst) || ip_is_own(dst)) return true;

    ip4_addr_t sa = { lwip_htonl(src) }, d = { lwip_htonl(dst) };
    struct netif *out = ip4_route_src(&sa, &d);
    if (src != 0 && out != NULL) {
        struct ip_hdr h;
        memset(&h, 0, sizeof h);
        h.src = sa;
        h.dest = d;
        h._proto = 17;
        if (__wrap_ip_napt_forward(NULL, &h, &s.nif[0], out) != ERR_OK) out = NULL;
    }
    char want[16], got[16], why[160];
    name_netif(out, want, sizeof want);
    route_explain(src, dst, got, sizeof got, why, sizeof why);
    prop_check(strcmp(want, got) == 0);
    prop_check(why[0] != '\0');
    return true;
}
#endif

int main(void)
{
    (void)prop_text;   /* prop.h defines it for text-driven properties */
#if ROUTE_LEVEL == 0
    (void)prop_scenario;   /* only the later properties build random layouts */
#endif
    PROP_RUN("addr_classes", prop_addr_classes);
#if ROUTE_LEVEL >= 1
    PROP_RUN("find_wg_identity", prop_find_wg_identity);
#endif
#if ROUTE_LEVEL == 0
    PROP_RUN("lan_bypass_cgnat_uplink", prop_lan_bypass_cgnat_uplink);
#elif ROUTE_LEVEL == 1
    PROP_RUN("lan_bypass_down_netif", prop_lan_bypass_down_netif);
#else
#if ROUTE_LEVEL == 3
    PROP_RUN("onlink_longest", prop_onlink_longest);
    PROP_RUN("exit_node_fails_closed", prop_exit_node_fails_closed);
    PROP_RUN("resolver_stays_outside_tunnel", prop_resolver_stays_outside_tunnel);
    PROP_RUN("lookup_page_tells_the_truth", prop_lookup_page_tells_the_truth);
#endif
    PROP_RUN("cgnat_uplink_exception", prop_cgnat_uplink_exception);
    PROP_RUN("lan_bypass_never_down", prop_lan_bypass_never_down);
#endif
    return prop_report();
}
