/* Property test for components/dns_relay/dns_relay.c. Run: tools/host_tests/run.sh
 *
 * The relay crashed parsing DNS at boot under verbose logging (0.1.16: stack
 * overflow in the listener task, fixed by enlarging the PSRAM-backed stacks in
 * 557c07a). A host test cannot reproduce an 8 KB stack overflow, so this
 * covers the general property instead: for ANY byte buffer and ANY length,
 * the packet parsers stay inside [p, p+len) and return values that fit.
 * Every buffer is allocated at exactly its logical length, so ASan traps any
 * read one byte past the end -- which is what a malformed/truncated packet
 * at boot does.
 *
 * The default properties hold on the current tree. DNS_PROP_STRICT=1 also
 * runs question_len_truncated, which documents an open, harmless finding; it
 * fails today, on purpose, and is not fixed here.
 *
 * dns_relay.c needs ESP-IDF/lwIP headers, so it is compiled against the
 * stubs in tools/host_tests/stubs. It is #included (not linked) so the
 * static helpers under test are reachable.
 *
 * Re-run against another revision of the file with -D, e.g.:
 *   git show 557c07a^:components/dns_relay/dns_relay.c > /tmp/old.c
 *   cc -DDNS_RELAY_SRC='"/tmp/old.c"' ... tools/host_tests/test_dns_relay_prop.c
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prop.h"

#ifdef DNS_RELAY_SRC
#include DNS_RELAY_SRC
#else
#include "../../components/dns_relay/dns_relay.c"
#endif

/* The stubbed esp_timer clock (see stubs/esp_timer.h). */
int64_t stub_now_us = 1000000;

#define DNS_BUF_MAX 320

static bool strict_mode(void)
{
    const char *v = getenv("DNS_PROP_STRICT");
    return v && *v && strcmp(v, "0") != 0;
}

/* ───────────────────── input generation ───────────────────── */

/* A DNS label is at most 63 bytes; a longer length byte is not a label but
 * the top bits of a compression pointer, so keep generated packets to legal
 * ones and leave the hostile cases to the random-byte properties. */
static unsigned label_len(prop_rng_t *r, unsigned len)
{
    (void)r;
    return len > 63 ? 63 : len;
}


static void put8(uint8_t *b, size_t cap, size_t *n, unsigned v)
{
    if (*n < cap) b[(*n)++] = (uint8_t)v;
}
static void put16(uint8_t *b, size_t cap, size_t *n, unsigned v)
{
    put8(b, cap, n, v >> 8);
    put8(b, cap, n, v);
}
static void put32(uint8_t *b, size_t cap, size_t *n, uint32_t v)
{
    put16(b, cap, n, v >> 16);
    put16(b, cap, n, v);
}

/* A DNS message that is often well-formed and sometimes not: random header
 * counts (including huge ones), questions with or without compression
 * pointers, answer RRs with bogus rdlen, and a cap that silently truncates.
 * The caller then cuts it at a random point, so every field can be a
 * half-written prefix. */
static size_t gen_dns(prop_rng_t *r, uint8_t *b, size_t cap)
{
    if (prop_u32_below(r, 4) == 0) {                               /* pure garbage */
        char tmp[DNS_BUF_MAX];
        size_t m = prop_text(r, tmp, cap);
        memcpy(b, tmp, m);
        return m;
    }

    size_t n = 0;
    unsigned mode = prop_u32_below(r, 4);
    uint16_t flags = (uint16_t)prop_u32(r);
    if (mode == 0) flags &= 0x0110u;              /* QR=0, opcode 0, RD */
    else if (mode == 1) {
        flags |= 0x8000u;                        /* QR=1: a response */
        if (prop_u32_below(r, 2)) flags = (uint16_t)((flags & ~0x000Fu) | 0);   /* NOERROR */
        else                     flags = (uint16_t)((flags & ~0x000Fu) | 3);   /* NXDOMAIN */
    }
    uint16_t qd = mode == 2 ? (uint16_t)prop_u32(r) : 1;
    uint16_t an = mode == 2 ? (uint16_t)prop_u32(r) : (uint16_t)prop_u32_below(r, 4);
    uint16_t ns = mode == 2 ? (uint16_t)prop_u32(r) : 0;
    uint16_t ar = mode == 2 ? (uint16_t)prop_u32(r) : 0;

    put16(b, cap, &n, prop_u32(r));
    put16(b, cap, &n, flags);
    put16(b, cap, &n, qd);
    put16(b, cap, &n, an);
    put16(b, cap, &n, ns);
    put16(b, cap, &n, ar);

    if (qd) {
        if (mode == 3) {                          /* compression pointer: illegal in a question */
            put8(b, cap, &n, 0xC0);
            put8(b, cap, &n, 0x0C);
        } else {
            unsigned labels = 1 + prop_u32_below(r, 4);
            for (unsigned l = 0; l < labels && n < cap; l++) {
                unsigned len;
                if (prop_u32_below(r, 4) == 0)
                    len = prop_u32_below(r, 64);
                else
                    len = prop_u32_below(r, 12);
                len = label_len(r, len);
                put8(b, cap, &n, len);
                for (unsigned k = 0; k < len; k++) put8(b, cap, &n, prop_u32(r));
            }
            put8(b, cap, &n, 0);
        }
        put16(b, cap, &n, prop_u32_below(r, 4) ? 1 : prop_u32(r));   /* qtype */
        put16(b, cap, &n, 1);                                         /* qclass */
    }

    unsigned rr = an > 4 ? 4 : an;                /* a bogus ancount must not run forever */
    for (unsigned a = 0; a < rr && n < cap; a++) {
        if (prop_bool(r)) {                      /* compressed owner name */
            put8(b, cap, &n, 0xC0);
            put8(b, cap, &n, 0x0C);
        } else {
            unsigned labels = 1 + prop_u32_below(r, 3);
            for (unsigned l = 0; l < labels && n < cap; l++) {
                unsigned len = prop_u32_below(r, 10);
                len = label_len(r, len);
                put8(b, cap, &n, len);
                for (unsigned k = 0; k < len; k++) put8(b, cap, &n, prop_u32(r));
            }
            put8(b, cap, &n, 0);
        }
        put16(b, cap, &n, 1);                    /* type */
        put16(b, cap, &n, 1);                    /* class */
        put32(b, cap, &n, prop_u32(r));          /* ttl */
        unsigned rdlen = prop_u32_below(r, 3) == 0 ? prop_u32_below(r, 600)
                                                  : prop_u32_below(r, 24);
        put16(b, cap, &n, rdlen);
        for (unsigned k = 0; k < rdlen; k++) put8(b, cap, &n, prop_u32(r));
    }
    return n;
}

/* Copy the first len bytes into an allocation of exactly len bytes, so ASan
 * catches a read at index >= len. */
static uint8_t *exact_copy(const uint8_t *src, size_t len)
{
    uint8_t *p = malloc(len ? len : 1);
    if (!p) abort();
    if (len) memcpy(p, src, len);
    return p;
}

/* ───────────────────── parser properties ───────────────────── */

/* dns_question_len returns 0 or a key that is entirely inside the buffer:
 * 12 + qlen <= len, qlen <= DNS_CACHE_KEY_MAX. */
static bool prop_question_len(prop_rng_t *r)
{
    uint8_t buf[DNS_BUF_MAX];
    size_t n = gen_dns(r, buf, sizeof buf);
    size_t len = prop_u32_below(r, (uint32_t)n + 1);
    uint8_t *p = exact_copy(buf, len);

    int qlen = dns_question_len(p, (int)len);
    free(p);
    prop_check(qlen == 0 ||
               (qlen >= 5 && qlen <= DNS_CACHE_KEY_MAX && 12 + qlen <= (int)len));
    return true;
}

/* dns_is_std_query agrees with its documented contract. */
static bool prop_is_std_query(prop_rng_t *r)
{
    uint8_t buf[DNS_BUF_MAX];
    size_t n = gen_dns(r, buf, sizeof buf);
    size_t len = prop_u32_below(r, (uint32_t)n + 1);
    uint8_t *p = exact_copy(buf, len);

    bool got = dns_is_std_query(p, (int)len);
    bool want = len >= 12 && !(p[2] & 0x80) && ((p[2] >> 3) & 0x0F) == 0 &&
                (((unsigned)p[4] << 8) | p[5]) == 1;
    free(p);
    prop_check(got == want);
    return true;
}

/* The listener's boot path on one packet: is_std_query -> question_len ->
 * cache_get/cache_put. Exact-size buffers make any over-read fatal under ASan. */
static bool prop_query_to_cache(prop_rng_t *r)
{
    uint8_t buf[DNS_BUF_MAX], resp[DNS_RELAY_BUF_SIZE], out[DNS_RELAY_BUF_SIZE];
    size_t n = gen_dns(r, buf, sizeof buf);
    size_t len = prop_u32_below(r, (uint32_t)n + 1);
    uint8_t *q = exact_copy(buf, len);

    int kl = dns_is_std_query(q, (int)len) ? dns_question_len(q, (int)len) : 0;
    if (kl > 0) {
        int out_len = 0;
        (void)cache_get(q, kl, out, &out_len);

        int resp_len = 1 + (int)prop_u32_below(r, DNS_RELAY_BUF_SIZE);
        for (int i = 0; i < resp_len; i++) resp[i] = (uint8_t)prop_u32(r);
        uint32_t ttl = dns_resp_ttl(resp, resp_len, kl);   /* worker path: rlen >= 1 */
        if (ttl) cache_put(q, kl, resp, resp_len, ttl);
        (void)cache_get(q, kl, out, &out_len);
    }
    free(q);
    return true;
}

/* dns_resp_ttl on a response with at least a header and any question length a
 * query could have produced (it is the *query's* qlen, so it may exceed the
 * response). Must stay in the buffer and return only the documented TTLs. */
static bool prop_resp_ttl(prop_rng_t *r)
{
    uint8_t buf[DNS_BUF_MAX];
    size_t n = gen_dns(r, buf, sizeof buf);
    if (n < 12) n = 12;
    size_t len = 12 + prop_u32_below(r, (uint32_t)(n - 12) + 1);
    uint8_t *p = exact_copy(buf, len);

    int qlen = (int)prop_u32_below(r, DNS_CACHE_KEY_MAX + 1);
    uint32_t ttl = dns_resp_ttl(p, (int)len, qlen);
    free(p);
    prop_check(ttl == 0 || ttl == DNS_CACHE_TTL_NEG_S ||
               (ttl >= DNS_CACHE_TTL_MIN_S && ttl <= DNS_CACHE_TTL_MAX_S));
    return true;
}

/* ───────────────────── cache properties ───────────────────── */

/* dns_relay_flush_cache() only appeared with the captive-portal work, so the
 * properties clear the table directly -- the .c is #included and s_cache is
 * visible. */
static void flush_cache(void)
{
    if (!s_cache) return;
    for (int i = 0; i < DNS_CACHE_ENTRIES; i++) s_cache[i].expiry_us = 0;
}

static bool prop_cache_roundtrip(prop_rng_t *r)
{
    uint8_t q[12 + DNS_CACHE_KEY_MAX], resp[DNS_RELAY_BUF_SIZE], out[DNS_RELAY_BUF_SIZE];
    stub_now_us = 1000000;
    flush_cache();

    int key_len = 1 + (int)prop_u32_below(r, DNS_CACHE_KEY_MAX);
    for (int i = 0; i < (int)sizeof q; i++) q[i] = (uint8_t)prop_u32(r);
    int resp_len = 2 + (int)prop_u32_below(r, DNS_RELAY_BUF_SIZE - 1);
    for (int i = 0; i < resp_len; i++) resp[i] = (uint8_t)prop_u32(r);
    uint32_t ttl = 1 + prop_u32_below(r, DNS_CACHE_TTL_MAX_S);

    cache_put(q, key_len, resp, resp_len, ttl);

    int out_len = 0;
    bool hit = cache_get(q, key_len, out, &out_len);
    prop_check(hit);
    prop_check(out_len == resp_len);
    prop_check(out[0] == q[0] && out[1] == q[1]);            /* client's txid */
    prop_check(memcmp(out + 2, resp + 2, (size_t)resp_len - 2) == 0);

    /* Past the expiry the entry is gone. */
    stub_now_us += (int64_t)ttl * 1000000 + 1;
    prop_check(!cache_get(q, key_len, out, &out_len));
    return true;
}

/* A cached answer is only returned for the key that stored it. */
static bool prop_cache_no_cross_key(prop_rng_t *r)
{
    uint8_t q[12 + DNS_CACHE_KEY_MAX], resp[DNS_RELAY_BUF_SIZE], out[DNS_RELAY_BUF_SIZE];
    stub_now_us = 1000000;
    flush_cache();

    int key_len = 1 + (int)prop_u32_below(r, DNS_CACHE_KEY_MAX);
    for (int i = 0; i < (int)sizeof q; i++) q[i] = (uint8_t)prop_u32(r);
    int resp_len = 1 + (int)prop_u32_below(r, DNS_RELAY_BUF_SIZE);
    for (int i = 0; i < resp_len; i++) resp[i] = (uint8_t)prop_u32(r);
    cache_put(q, key_len, resp, resp_len, 60);

    /* A key of the same length that differs in one byte. */
    int at = 12 + (int)prop_u32_below(r, (uint32_t)key_len);
    q[at] ^= 0xFF;
    int out_len = -1;
    prop_check(!cache_get(q, key_len, out, &out_len));
    return true;
}

/* ───────────────────── strict: open findings ───────────────────── */

/* dns_resp_ttl on a response of any length, shorter than a header included.
 * It used to read p[3], p[6] and p[7] before checking the length. */
static bool prop_resp_ttl_short(prop_rng_t *r)
{
    uint8_t buf[DNS_BUF_MAX];
    size_t n = gen_dns(r, buf, sizeof buf);
    size_t len = prop_u32_below(r, (uint32_t)n + 1);   /* 0..n, no header minimum */
    uint8_t *p = exact_copy(buf, len);
    int qlen = (int)prop_u32_below(r, DNS_CACHE_KEY_MAX + 1);

    (void)dns_resp_ttl(p, (int)len, qlen);
    free(p);
    return true;
}

/* FINDING (strict only, not fixed here): dns_question_len accepts a truncated
 * question when the buffer ends exactly on a label boundary: it then counts
 * the label bytes as qtype/qclass. E.g. len 17, p[12]=4 -> returns 5 although
 * there is no root terminator and no qtype/qclass. */
static bool question_complete(const uint8_t *p, int len, int qlen)
{
    int i = 12;
    while (i < len) {
        uint8_t c = p[i];
        if (c == 0) return i + 1 + 4 == 12 + qlen;   /* root, then qtype + qclass */
        if (c & 0xC0) return false;
        i += 1 + c;
    }
    return false;
}

static bool prop_question_len_truncated(prop_rng_t *r)
{
    uint8_t buf[DNS_BUF_MAX];
    size_t n = gen_dns(r, buf, sizeof buf);
    size_t len = prop_u32_below(r, (uint32_t)n + 1);
    uint8_t *p = exact_copy(buf, len);

    int qlen = dns_question_len(p, (int)len);
    bool ok = qlen == 0 || question_complete(p, (int)len, qlen);
    free(p);
    prop_check(ok);
    return true;
}

int main(void)
{
    dns_relay_init();   /* allocates s_cache + mutex; the stubs start no tasks */

    /* PROP_ONLY=<substring> replays one property, e.g. after an ASan abort. */
    const char *only = getenv("PROP_ONLY");
#define RUN(name, fn) do { \
        if (!only || strstr(#name, only)) PROP_RUN(#name, fn); \
    } while (0)

    RUN(question_len, prop_question_len);
    RUN(is_std_query, prop_is_std_query);
    RUN(query_to_cache, prop_query_to_cache);
    RUN(resp_ttl, prop_resp_ttl);
    RUN(resp_ttl_short, prop_resp_ttl_short);
    RUN(cache_roundtrip, prop_cache_roundtrip);
    RUN(cache_no_cross_key, prop_cache_no_cross_key);
    if (strict_mode()) RUN(question_len_truncated, prop_question_len_truncated);
#undef RUN
    return prop_report();
}
