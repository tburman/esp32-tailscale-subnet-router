/* Model check of main/captive_logic.c. Run: tools/verify/run.sh
 *
 * PROP 1-2 feed captive_classify() every possible answer of LEN bytes; run.sh
 * goes through the lengths. PROP 3-6 start from any state that satisfies sane() and take one step
 * with any input. sane() holds after init and every step keeps it, so what
 * they say holds after any number of steps.
 *
 * SPDX-License-Identifier: MIT
 */
#include <string.h>
#include "verify.h"

/* cbmc has no model of these two. This memchr may return any match, or none:
 * more than the real one can do, so what holds here holds for the real one. */
size_t nondet_size(void);
void *memchr(const void *s, int c, size_t n)
{
    ASSERT(__CPROVER_r_ok(s, n), "memchr reads outside the answer");
    size_t i = nondet_size();
    if (i >= n) return NULL;
    ASSUME(((const unsigned char *)s)[i] == (unsigned char)c);
    return (void *)((const unsigned char *)s + i);
}
static unsigned char lower(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int strncasecmp(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        int d = lower((unsigned char)a[i]) - lower((unsigned char)b[i]);
        if (d != 0 || a[i] == '\0') return d;
    }
    return 0;
}

/* What captive_classify() may rely on: a header's value lies inside the header
 * block. PROP 7 proves it of the real function, which run.sh renames in the
 * copy it gives us (CAPTIVE_SRC). */
static bool value_inside(const char *v, size_t vlen, const char *head, const char *end)
{
    return v >= head && v <= end && vlen <= (size_t)(end - v);
}
static const char *find_header(const char *head, const char *end, const char *name, size_t *vlen)
{
    (void)name;
    size_t at = nondet_size();
    if (at > (size_t)(end - head)) return NULL;
    *vlen = nondet_size();
    ASSUME(value_inside(head + at, *vlen, head, end));
    return head + at;
}

#include CAPTIVE_SRC

#define URL_MAX 14

static captive_logic_t l;

static bool sane(int64_t now)
{
    if (l.state < CAPTIVE_OFFLINE || l.state > CAPTIVE_NO_INTERNET) return false;
    if (l.auto_next < 0 || l.auto_next >= CAPTIVE_AUTO_MAX) return false;
    for (int i = 0; i < CAPTIVE_AUTO_MAX; i++)
        if (l.auto_started_ms[i] < -CAPTIVE_AUTO_PERIOD_MS || l.auto_started_ms[i] > now) return false;
    if (l.window_open && l.state == CAPTIVE_OFFLINE) return false;
    if (l.window_open && l.window_ends_ms > now + CAPTIVE_WINDOW_MS) return false;
    return l.portal_url[sizeof l.portal_url - 1] == '\0';
}

static char s_url[CAPTIVE_URL_MAX];   /* any bytes, perhaps without a NUL */

/* One call of any entry point. Returns which. */
enum { UPLINK, PROBE, OPEN, CLOSE, TICK };
static bool s_tunnel_up;
static uint8_t any_step(int64_t now)
{
    uint8_t op = nondet_u8();
    ASSUME(op <= TICK);
    s_tunnel_up = nondet_bool();
    if (op == UPLINK)     captive_logic_uplink(&l, nondet_bool());
    else if (op == PROBE) {
        uint8_t v = nondet_u8();
        ASSUME(v <= CAPTIVE_PROBE_PORTAL);
        captive_logic_probe(&l, (captive_probe_result_t)v, nondet_bool() ? s_url : NULL, s_tunnel_up, now);
    }
    else if (op == OPEN)  (void)captive_logic_open(&l, now);
    else if (op == CLOSE) captive_logic_close(&l);
    else                  captive_logic_tick(&l, now);
    return op;
}

captive_logic_t nondet_logic(void);

int main(void)
{
#if PROP == 7
    char block[LEN];   /* not initialised: any bytes */
    size_t vlen = 0;
    char name[3];        /* any header name; a short one leaves room for a value */
    name[2] = '\0';
    const char *v = find_header_real(block, block + LEN, name, &vlen);
    ASSUME(v != NULL);
    ASSERT(value_inside(v, vlen, block, block + LEN), "the value lies outside the headers");
#elif PROP <= 2
    char resp[LEN], url[URL_MAX];   /* not initialised: any bytes */
#if PROP == 1
    /* Bounds and pointer checks are on: nothing outside the answer is read. */
    captive_probe_result_t r = captive_classify(resp, sizeof resp, url, sizeof url);
    ASSERT(strlen(url) < sizeof url, "the URL is not terminated");
    ASSERT(url[0] == '\0' || r == CAPTIVE_PROBE_PORTAL, "a URL without a portal");
#else
    /* The URL becomes a link in the web UI: absolute http(s) with a host, and
     * nothing that could end the attribute or start markup. */
    (void)captive_classify(resp, sizeof resp, url, sizeof url);
    ASSUME(url[0] != '\0');
    size_t scheme = strncasecmp(url, "http://", 7) == 0 ? 7 : strncasecmp(url, "https://", 8) == 0 ? 8 : 0;
    ASSERT(scheme != 0, "the URL is not http(s)");
    ASSERT(url[scheme] != '\0' && url[scheme] != '/' && url[scheme] != '?' && url[scheme] != '#',
           "the URL has no host");
    uint8_t i = nondet_u8();
    ASSUME(i < strlen(url));
    char c = url[i];
    ASSERT(c > 0x20 && c < 0x7F && c != '"' && c != '\'' && c != '<' && c != '>' && c != '\\' && c != '`',
           "the URL holds markup");
#endif
#else
    int64_t now = nondet_i64();
    ASSUME(now >= 0 && now < (int64_t)1 << 50);
#if PROP == 3
    if (nondet_bool()) {
        captive_logic_init(&l, nondet_bool());
    } else {
        int64_t before = nondet_i64();
        ASSUME(before >= 0 && before <= now);
        l = nondet_logic();
        ASSUME(sane(before));
        __CPROVER_havoc_object(s_url);
        (void)any_step(now);
    }
    /* Includes: an open window ends within CAPTIVE_WINDOW_MS, and none is open
     * without an uplink. */
    ASSERT(sane(now), "a step leaves a broken state");
#else
    l = nondet_logic();
    ASSUME(sane(now));
    captive_logic_t old = l;
    uint8_t op = any_step(now);
    bool opened = l.window_open && (!old.window_open || l.window_ends_ms != old.window_ends_ms);
#if PROP == 4
    /* The hourly limit. An automatic window replaces the oldest of the last
     * CAPTIVE_AUTO_MAX start times, which must be an hour old; nothing else
     * touches them. So any CAPTIVE_AUTO_MAX + 1 starts span at least an hour,
     * whatever the network does in between. */
    if (opened && op != OPEN) {
        ASSERT(now - old.auto_started_ms[old.auto_next] >= CAPTIVE_AUTO_PERIOD_MS, "over the hourly limit");
        ASSERT(l.auto_started_ms[old.auto_next] == now, "an automatic window was not recorded");
        ASSERT(l.auto_next == (old.auto_next + 1) % CAPTIVE_AUTO_MAX, "the ring did not advance");
    } else {
        ASSERT(l.auto_next == old.auto_next, "the ring moved");
        for (int i = 0; i < CAPTIVE_AUTO_MAX; i++)
            ASSERT(l.auto_started_ms[i] == old.auto_started_ms[i], "a start time was forgotten");
    }
#elif PROP == 5
    /* When a window may open by itself: only on finding a portal, with the
     * setting on, the tunnel down, and not after a close by hand. */
    ASSUME(opened && op != OPEN);
    ASSERT(op == PROBE && l.state == CAPTIVE_PORTAL, "opened without a portal");
    ASSERT(old.auto_window && !s_tunnel_up && !old.auto_declined, "opened against the settings");
#elif PROP == 6
    /* When it must be shut. */
    if (op == UPLINK || op == CLOSE) ASSERT(!l.window_open, "still open after a disconnect or close");
    if (op == TICK) ASSERT(!l.window_open || now < l.window_ends_ms, "still open after its time");
    if (op == CLOSE) ASSERT(l.auto_declined, "a close by hand was forgotten");
    if (op != UPLINK && old.auto_declined) ASSERT(l.auto_declined, "a close by hand was forgotten");
#else
#error "define PROP"
#endif
#endif
#endif
    REACHED();
    return 0;
}
