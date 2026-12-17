/* Property tests for main/captive_logic.c. Run: tools/host_tests/run.sh
 *
 * Each property states what must hold for every input, so a regression in
 * any of these is caught by a random draw, not only by the one input from
 * the bug report (see tools/host_tests/BUGS.md).
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <string.h>

#include "captive_logic.h"
#include "prop.h"

/* ───────────────── Probe parsing ───────────────── */

static bool url_looks_safe(const char *u, size_t len)
{
    size_t scheme;
    if (len > 7 && strncasecmp(u, "http://", 7) == 0) scheme = 7;
    else if (len > 8 && strncasecmp(u, "https://", 8) == 0) scheme = 8;
    else return false;
    if (u[scheme] == '/' || u[scheme] == '?' || u[scheme] == '#') return false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)u[i];
        if (c <= 0x20 || c >= 0x7F) return false;
        if (strchr("\"'<>\\`", c)) return false;
    }
    return true;
}

/* Whatever bytes arrive, the parser stays inside them (ASan), returns a
 * known verdict, and only ever hands out a well-formed, safe URL that fits
 * the caller's buffer. */
static bool prop_classify_garbage(prop_rng_t *r)
{
    char resp[512];
    size_t len = prop_text(r, resp, sizeof resp);
    char url[CAPTIVE_URL_MAX];
    size_t size = (size_t)prop_u32_below(r, 8) == 0
                  ? prop_u32_below(r, 40)            /* tiny buffers too */
                  : sizeof url;
    if (size == 0) size = 1;
    memset(url, 'x', sizeof url);
    captive_probe_result_t v = captive_classify(resp, len, url, size);
    prop_check(v == CAPTIVE_PROBE_FAILED || v == CAPTIVE_PROBE_ONLINE || v == CAPTIVE_PROBE_PORTAL);
    prop_check(strnlen(url, size) < size);           /* NUL-terminated */
    if (url[0]) {
        size_t ulen = strlen(url);
        prop_check(ulen < size);
        prop_check(url_looks_safe(url, ulen));
    }
    return true;
}

/* A Location header that was cut off before its newline must never be
 * taken as the address (61df71f: a 633-byte openNDS redirect was dropped by
 * the old 384-byte limit, and a cut-off line used to be accepted). */
static bool prop_classify_truncated(prop_rng_t *r)
{
    char full[600];
    const char *prefix = "HTTP/1.1 302 Found\r\nServer: x\r\nLocation: http://status.client:2050/preauth/?fas=";
    size_t n = strlen(prefix);
    memcpy(full, prefix, n);
    size_t rest = 1 + prop_u32_below(r, (uint32_t)(sizeof full - n - 1));
    if (n + rest > sizeof full - 1) rest = sizeof full - 1 - n;
    for (size_t i = 0; i < rest; i++) full[n + i] = (char)('a' + prop_u32_below(r, 3));
    size_t len = n + rest;
    char url[CAPTIVE_URL_MAX];
    captive_probe_result_t v = captive_classify(full, len, url, sizeof url);
    prop_check(v == CAPTIVE_PROBE_PORTAL);
    /* No terminating "\r\n" on the Location line: nothing may be accepted. */
    prop_check(url[0] == '\0');
    return true;
}

/* Any complete, safe URL in a Location line comes back unchanged, however
 * long (up to the buffer). */
static bool prop_classify_roundtrip(prop_rng_t *r)
{
    char want[CAPTIVE_URL_MAX], resp[CAPTIVE_URL_MAX + 128], url[CAPTIVE_URL_MAX];
    const char *scheme = prop_bool(r) ? "http://" : "https://";
    size_t n = (size_t)snprintf(want, sizeof want, "%s", scheme);
    size_t body = 1 + prop_u32_below(r, (uint32_t)(sizeof want - n - 2));
    for (size_t i = 0; i < body; i++) {
        static const char ok[] = "abcdefghijklmnopqrstuvwxyz0123456789._~-/%?=&+:@!$()*,";
        want[n + i] = ok[prop_u32_below(r, sizeof ok - 1)];
    }
    if (want[n] == '/' || want[n] == '?' || want[n] == '#') want[n] = 'h';
    want[n + body] = '\0';
    int rl = snprintf(resp, sizeof resp, "HTTP/1.1 307 Temporary Redirect\r\nConnection: close\r\nLocation: %s\r\nContent-Length: 7\r\n\r\n", want);
    prop_check(rl > 0 && (size_t)rl < sizeof resp);
    prop_check(captive_classify(resp, (size_t)rl, url, sizeof url) == CAPTIVE_PROBE_PORTAL);
    prop_check(strcmp(url, want) == 0);
    return true;
}

/* Anything a hostile portal puts in Location is dropped unless it is a safe
 * absolute http(s) URL: no javascript:, no relative path, no markup. */
static bool prop_classify_hostile_location(prop_rng_t *r)
{
    char loc[64], resp[160], url[CAPTIVE_URL_MAX];
    size_t n = prop_text(r, loc, sizeof loc - 1);
    loc[n] = '\0';
    int rl = snprintf(resp, sizeof resp, "HTTP/1.1 302 Found\r\nLocation: %s\r\n\r\n", loc);
    prop_check(rl > 0 && (size_t)rl < sizeof resp);
    prop_check(captive_classify(resp, (size_t)rl, url, sizeof url) == CAPTIVE_PROBE_PORTAL);
    if (url[0]) prop_check(url_looks_safe(url, strlen(url)));
    return true;
}

/* ───────────────── Window state machine ───────────────── */

/* Any sequence of probes, uplink changes, ticks and manual opens keeps the
 * invariants the device relies on: a window exists only with an uplink, an
 * automatic window never outlives CAPTIVE_WINDOW_MS, at most
 * CAPTIVE_AUTO_MAX automatic windows open in any hour, and portal_url is
 * always a terminated string inside the struct. */
static bool prop_window_invariants(prop_rng_t *r)
{
    captive_logic_t l;
    captive_logic_init(&l, prop_bool(r));
    int64_t now = 0;
    int64_t autos[64];
    int nautos = 0;
    int steps = 20 + (int)prop_u32_below(r, 200);
    char url[CAPTIVE_URL_MAX];

    for (int s = 0; s < steps; s++) {
        now += (int64_t)prop_u32_below(r, 120000);
        switch (prop_u32_below(r, 6)) {
        case 0: captive_logic_uplink(&l, prop_bool(r)); break;
        case 1: captive_logic_tick(&l, now); break;
        case 2: captive_logic_close(&l); break;
        case 3: captive_logic_open(&l, now); break;
        default: {
            size_t n = prop_text(r, url, sizeof url - 1);
            url[n] = '\0';
            captive_probe_result_t p = (captive_probe_result_t)prop_u32_below(r, 3);
            bool was = l.window_open;
            captive_logic_probe(&l, p, url, prop_u32_below(r, 5) == 0, now);
            if (!was && l.window_open && l.opened_automatically && nautos < 64)
                autos[nautos++] = now;
            break;
        }
        }
        prop_check(l.state >= CAPTIVE_OFFLINE && l.state <= CAPTIVE_NO_INTERNET);
        prop_check(strnlen(l.portal_url, sizeof l.portal_url) < sizeof l.portal_url);
        if (l.window_open) prop_check(l.state != CAPTIVE_OFFLINE);
        /* The device ticks every second: after that no window outlives its end. */
        captive_logic_tick(&l, now);
        if (l.window_open) prop_check(now < l.window_ends_ms);
        /* At most CAPTIVE_AUTO_MAX automatic windows in any hour window. */
        for (int i = 0; i < nautos; i++) {
            int in_hour = 0;
            for (int j = 0; j < nautos; j++)
                if (autos[j] >= autos[i] && autos[j] < autos[i] + CAPTIVE_AUTO_PERIOD_MS) in_hour++;
            prop_check(in_hour <= CAPTIVE_AUTO_MAX);
        }
    }
    return true;
}

int main(void)
{
    PROP_RUN("classify_garbage", prop_classify_garbage);
    PROP_RUN("classify_truncated_location", prop_classify_truncated);
    PROP_RUN("classify_roundtrip", prop_classify_roundtrip);
    PROP_RUN("classify_hostile_location", prop_classify_hostile_location);
    PROP_RUN("window_invariants", prop_window_invariants);
    return prop_report();
}
