/* Small property-testing helper for the host tests.
 *
 * A property states what must hold for every input; this header supplies
 * the input side: a seeded PRNG (xorshift64*, so a reported seed replays
 * exactly), an iteration count and a fail() that prints the seed.
 *
 *   PROP_SEED   first seed (default 0x5eed); every iteration uses a seed
 *               derived from it, so a failure prints the seed to replay.
 *   PROP_N      iterations per property (default 10000).
 *
 * Usage:
 *   static void my_property(prop_rng_t *r) { ... prop_check(cond); }
 *   int main(void) { PROP_RUN("my_property", my_property); return prop_report(); }
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef PROP_H
#define PROP_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint64_t s; } prop_rng_t;

static int    prop_failures;
static uint64_t prop_seed_now;

static uint64_t prop_env_u64(const char *name, uint64_t fallback)
{
    const char *v = getenv(name);
    if (!v || !*v) return fallback;
    char *end = NULL;
    unsigned long long n = strtoull(v, &end, 0);
    if (end == v) return fallback;
    return (uint64_t)n;
}

static void prop_rng_seed(prop_rng_t *r, uint64_t seed)
{
    /* SplitMix64 the seed so nearby seeds give unrelated streams. */
    seed += 0x9e3779b97f4a7c15ull;
    seed = (seed ^ (seed >> 30)) * 0xbf58476d1ce4e5b9ull;
    seed = (seed ^ (seed >> 27)) * 0x94d049bb133111ebull;
    r->s = (seed ^ (seed >> 31)) | 1ull;
}

static uint64_t prop_u64(prop_rng_t *r)
{
    r->s ^= r->s >> 12;
    r->s ^= r->s << 25;
    r->s ^= r->s >> 27;
    return r->s * 0x2545f4914f6cdd1dull;
}

static uint32_t prop_u32(prop_rng_t *r) { return (uint32_t)(prop_u64(r) >> 32); }

/* Uniform enough for tests: Lemire's multiply-shift with rejection-free
 * bias that is irrelevant at this scale. n == 0 returns 0. */
static uint32_t prop_u32_below(prop_rng_t *r, uint32_t n)
{
    if (n == 0) return 0;
    return (uint32_t)(((uint64_t)prop_u32(r) * n) >> 32);
}

static bool prop_bool(prop_rng_t *r) { return (prop_u32(r) & 1u) != 0; }

/* Fill up to max bytes, return how many were written (0..max). */
__attribute__((unused)) static size_t prop_bytes(prop_rng_t *r, uint8_t *buf, size_t max)
{
    size_t n = max ? (size_t)prop_u32_below(r, (uint32_t)(max > 255 ? 255 : max) + 1) : 0;
    for (size_t i = 0; i < n; i++) buf[i] = (uint8_t)prop_u32(r);
    return n;
}

/* Fill with bytes that look like DNS / HTTP / SNMP payloads often enough to
 * reach the interesting branches: mostly printable, sometimes any byte. */
__attribute__((unused)) static size_t prop_text(prop_rng_t *r, char *buf, size_t max)
{
    size_t n = prop_bytes(r, (uint8_t *)buf, max);
    for (size_t i = 0; i < n; i++) {
        uint32_t v = prop_u32(r);
        if (v % 7 == 0) buf[i] = (char)(v >> 8);               /* any byte */
        else if (v % 5 == 0) buf[i] = (char)(". \r\n:/-?=&%"[(v >> 8) % 12]);
        else buf[i] = (char)('a' + (v >> 8) % 26);
    }
    return n;
}

static void prop_fail(const char *name, const char *expr, const char *file, int line)
{
    prop_failures++;
    printf("PROP-FAIL %s:%d  %s  (seed=0x%016llx, replay with PROP_SEED=0x%016llx)\n",
           file, line, expr, (unsigned long long)prop_seed_now,
           (unsigned long long)prop_seed_now);
    (void)name;
}

#define prop_check(cond) do { if (!(cond)) { \
    prop_fail(__func__, #cond, __FILE__, __LINE__); return false; } } while (0)

/* One property: body runs once per iteration with a fresh rng. Returning
 * false stops the property (the body already said why). */
typedef bool (*prop_fn)(prop_rng_t *r);

static void prop_run(const char *name, prop_fn fn)
{
    uint64_t base = prop_env_u64("PROP_SEED", 0x5eed);
    uint64_t n    = prop_env_u64("PROP_N", 10000);
    int before    = prop_failures;
    for (uint64_t i = 0; i < n; i++) {
        prop_seed_now = base + i;
        prop_rng_t r;
        prop_rng_seed(&r, prop_seed_now);
        if (!fn(&r)) break;
    }
    if (prop_failures == before) printf("PROP-OK   %s  (%llu iterations)\n", name, (unsigned long long)n);
    else                        printf("PROP-BAD  %s\n", name);
    /* Flush now: a sanitizer abort at exit would drop buffered output. */
    fflush(stdout);
}

#define PROP_RUN(name, fn) prop_run_named(name, fn)

static void prop_run_named(const char *name, prop_fn fn)
{
    printf("-- %s\n", name);
    fflush(stdout);
    prop_run(name, fn);
}

static int prop_report(void)
{
    if (prop_failures) { printf("%d property failure(s)\n", prop_failures); return 1; }
    return 0;
}

#endif /* PROP_H */
