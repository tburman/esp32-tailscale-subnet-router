/* Model check of components/acl/acl.c. Run: tools/verify/run.sh
 *
 * A packet is any bytes, as the WiFi driver hands them over: with an Ethernet
 * header. run.sh goes through the lengths (LEN), and shortens the lists to
 * RULES entries. Rules are any values, entered through acl_add() as the web UI
 * does.
 *
 * SPDX-License-Identifier: MIT
 */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "verify.h"

#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "lwip/ip4.h"
#include "lwip/ip4_addr.h"
#include "lwip/inet.h"
#include "lwip/pbuf.h"
#include "lwip/prot/ip4.h"
#include "lwip/prot/tcp.h"
#include "lwip/prot/udp.h"
#include "acl.h"

/* FreeRTOS shims: one static mutex, single-threaded model. */
static int s_mutex;
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (SemaphoreHandle_t)&s_mutex; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t ticks) { (void)s; (void)ticks; return pdTRUE; }
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) { (void)s; return pdTRUE; }
void vSemaphoreDelete(SemaphoreHandle_t s) { (void)s; }

int64_t esp_timer_get_time(void) { return 0; }

/* The log line is formatted even when logging is off; the format result is
 * never examined here, so a no-op is faithful enough. */
int snprintf(char *s, size_t n, const char *fmt, ...)
{
    (void)fmt;
    if (n) s[0] = '\0';
    return 0;
}

#include "acl/acl.c"    /* -I components */

#define RULES MAX_ACL_ENTRIES

typedef struct {
    uint32_t src, s_mask, dest, d_mask;
    uint8_t  proto;
    uint16_t s_port, d_port;
    uint8_t  allow;
} rule_t;
static rule_t s_rules[RULES];
static const uint8_t s_list = ACL_TO_AP;

static uint8_t *s_ip;      /* the packet after its Ethernet header */
static int      s_ip_len;

static uint32_t word(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* What a rule says about a packet, written from the documentation. Ports are
 * the first four bytes after the IP header; only the first fragment has them. */
static bool rule_covers(const rule_t *r)
{
    uint8_t proto = s_ip[9];
    if (r->proto != 0 && r->proto != proto) return false;
    if (((word(s_ip + 12) ^ r->src) & r->s_mask) != 0) return false;
    if (((word(s_ip + 16) ^ r->dest) & r->d_mask) != 0) return false;
    if (r->s_port == 0 && r->d_port == 0) return true;
    int hl = (s_ip[0] & 0x0F) * 4;
    bool first = (s_ip[6] & 0x1F) == 0 && s_ip[7] == 0;
    if ((proto != 6 && proto != 17) || !first || s_ip_len < hl + 4) return false;
    uint16_t sp = (uint16_t)(s_ip[hl] << 8 | s_ip[hl + 1]), dp = (uint16_t)(s_ip[hl + 2] << 8 | s_ip[hl + 3]);
    return (r->s_port == 0 || r->s_port == sp) && (r->d_port == 0 || r->d_port == dp);
}

int main(void)
{
    uint8_t f[LEN];   /* not initialised: any bytes */
    const int len = LEN;
    struct pbuf p;
    memset(&p, 0, sizeof p);
    p.payload = f;
    p.len = p.tot_len = len;

    acl_init();
    for (int i = 0; i < RULES; i++) {
        rule_t *r = &s_rules[i];
        r->src = nondet_u32();  r->s_mask = nondet_u32();
        r->dest = nondet_u32(); r->d_mask = nondet_u32();
        r->proto = nondet_u8();
        r->s_port = nondet_u16(); r->d_port = nondet_u16();
        r->allow = nondet_bool() ? ACL_ALLOW : ACL_DENY;
        ASSERT(acl_add(s_list, r->src, r->s_mask, r->dest, r->d_mask, r->proto,
                       r->s_port, r->d_port, r->allow), "a rule was refused");
    }

#if PROP == 1
    /* Bounds and pointer checks are on. Any list, any packet, also no packet. */
    uint8_t list = nondet_u8();
    uint8_t v = acl_check_packet(list, nondet_bool() ? &p : NULL);
    ASSERT(v == ACL_DENY || v == ACL_ALLOW || v == ACL_NO_MATCH, "not a verdict");
    ASSERT(list == s_list || v == ACL_NO_MATCH, "an empty list decided");

#elif PROP == 2 || PROP == 3
    s_ip = f + 14;
    s_ip_len = len - 14;
    ASSUME(f[12] == 0x08 && f[13] == 0x00);
    ASSUME((s_ip[0] >> 4) == 4 && (s_ip[0] & 0x0F) >= 5);
    int want = -1;
    for (int i = RULES - 1; i >= 0; i--) if (rule_covers(&s_rules[i])) want = i;
    uint8_t v = acl_check_packet(s_list, &p);
#if PROP == 2
    /* The first rule that covers a packet decides; without one it passes. */
    ASSERT(v == (want < 0 ? ACL_NO_MATCH : s_rules[want].allow), "another verdict than the rules say");
#else
    for (int i = 0; i < RULES; i++)
        ASSERT(acl_lists[s_list][i].hit_count == (i == want ? 1u : 0u), "the wrong rule was counted");
#endif

#elif PROP == 4
    /* ARP and IPv6 are not for this firewall: they pass whatever the rules. */
    ASSUME( ((f[12] == 0x08 && f[13] == 0x06) || (f[12] == 0x86 && f[13] == 0xDD)));
    ASSERT(acl_check_packet(s_list, &p) == ACL_NO_MATCH, "ARP or IPv6 was judged");
#else
#error "define PROP"
#endif

    REACHED();
    return 0;
}
