/* Property test for components/acl/acl.c. Run: tools/host_tests/run.sh
 *
 * tools/verify/acl proves the same with cbmc, for lists of two rules; this runs
 * everywhere, with full lists.
 *
 * SPDX-License-Identifier: MIT
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prop.h"

#ifdef ACL_SRC
#include ACL_SRC
#else
#include "acl/acl.c"
#endif

static int s_mutex;
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (SemaphoreHandle_t)&s_mutex; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t t) { (void)s; (void)t; return pdTRUE; }
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) { (void)s; return pdTRUE; }
int64_t esp_timer_get_time(void) { return 0; }
int ip4addr_aton(const char *cp, ip4_addr_t *addr) { (void)cp; (void)addr; return 0; }

static uint8_t check(const uint8_t *frame, size_t len)
{
	uint8_t *exact = malloc(len ? len : 1);   /* ASan traps one byte too far */
	memcpy(exact, frame, len);
	struct pbuf p = { .payload = exact, .len = (u16_t)len, .tot_len = (u16_t)len };
	uint8_t v = acl_check_packet(ACL_TO_AP, &p);
	free(exact);
	return v;
}

/* Ethernet + IPv4 with options, then `payload` bytes of anything. */
static size_t gen_frame(prop_rng_t *r, uint8_t *f, uint8_t proto, uint16_t frag_units, size_t payload)
{
	size_t hl = 20 + 4 * prop_u32_below(r, 11);
	for (size_t i = 0; i < 14 + hl + payload; i++) f[i] = (uint8_t)prop_u32(r);
	f[12] = 0x08; f[13] = 0x00;
	f[14] = (uint8_t)(0x40 | hl / 4);
	f[20] = (uint8_t)((f[20] & 0xE0) | frag_units >> 8);   /* keep the flags */
	f[21] = (uint8_t)frag_units;
	f[23] = proto;
	return 14 + hl;
}

/* A rule on a port sees every packet that has ports, however short the sender
 * made the first fragment, and never takes data for ports. */
static bool port_rule_sees_fragments(prop_rng_t *r)
{
	uint8_t proto = prop_bool(r) ? IPPROTO_TCP : IPPROTO_UDP;
	uint16_t port = (uint16_t)(1 + prop_u32_below(r, 65535));
	uint8_t f[128];
	acl_init();
	prop_check(acl_add(ACL_TO_AP, 0, 0, 0, 0, proto, 0, port, ACL_DENY));

	size_t payload = 4 + prop_u32_below(r, 24);
	size_t l4 = gen_frame(r, f, proto, 0, payload);
	f[l4 + 2] = (uint8_t)(port >> 8); f[l4 + 3] = (uint8_t)port;
	prop_check(check(f, l4 + payload) == ACL_DENY);

	l4 = gen_frame(r, f, proto, (uint16_t)(1 + prop_u32_below(r, 0x1FFF)), payload);
	f[l4 + 2] = (uint8_t)(port >> 8); f[l4 + 3] = (uint8_t)port;
	prop_check(check(f, l4 + payload) == ACL_NO_MATCH);
	return true;
}

/* The first rule of a full list that covers the packet decides and is counted. */
static bool first_match_wins(prop_rng_t *r)
{
	uint8_t f[128], allow[MAX_ACL_ENTRIES];
	uint32_t src[MAX_ACL_ENTRIES], mask[MAX_ACL_ENTRIES];
	(void)gen_frame(r, f, IPPROTO_ICMP, 0, 0);
	uint32_t from;
	memcpy(&from, f + 26, 4);

	acl_init();
	int want = -1;
	for (int i = 0; i < MAX_ACL_ENTRIES; i++) {
		mask[i] = prop_u32_below(r, 8) ? 0xFFFFFFFFu : prop_u32(r);
		src[i] = prop_u32_below(r, 4) ? prop_u32(r) : from;
		allow[i] = prop_bool(r) ? ACL_ALLOW : ACL_DENY;
		prop_check(acl_add(ACL_TO_AP, src[i], mask[i], 0, 0, 0, 0, 0, allow[i]));
		if (want < 0 && ((src[i] ^ from) & mask[i]) == 0) want = i;
	}
	prop_check(!acl_add(ACL_TO_AP, 0, 0, 0, 0, 0, 0, 0, ACL_ALLOW));   /* full */
	prop_check(check(f, 14 + (size_t)(f[14] & 0x0F) * 4) == (want < 0 ? ACL_NO_MATCH : allow[want]));
	for (int i = 0; i < MAX_ACL_ENTRIES; i++)
		prop_check(acl_lists[ACL_TO_AP][i].hit_count == (i == want ? 1u : 0u));
	return true;
}

/* Any bytes of any length: no read outside them, and a verdict. */
static bool any_bytes(prop_rng_t *r)
{
	uint8_t f[128];
	size_t len = prop_bytes(r, f, sizeof f);
	if (len >= 15 && prop_bool(r)) { f[12] = 0x08; f[13] = 0; f[14] = (uint8_t)(0x40 | (f[14] & 0x0F)); }
	acl_init();
	prop_check(acl_add(ACL_TO_AP, 0, 0, 0, 0, 0, 0, (uint16_t)prop_u32(r), ACL_DENY));
	uint8_t v = check(f, len);
	prop_check(v == ACL_DENY || v == ACL_NO_MATCH);
	return true;
}

int main(void)
{
	PROP_RUN("acl_port_rule_sees_fragments", port_rule_sees_fragments);
	PROP_RUN("acl_first_match_wins", first_match_wins);
	PROP_RUN("acl_any_bytes", any_bytes);
	return prop_report();
}
