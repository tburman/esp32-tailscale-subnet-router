/* Property test for worker_task() in components/dns_relay/dns_relay.c: which
 * answer goes to which client. Run: tools/host_tests/run.sh
 *
 * The real worker loop runs against a simulated upstream resolver that
 * answers late, not at all, out of order or with junk, on a virtual clock.
 * A worker keeps its socket after a timeout, so the late answer to the
 * previous question is the first thing it reads for the next one.
 *
 * SPDX-License-Identifier: MIT
 */
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prop.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "lwip/sockets.h"
#include "esp_heap_caps.h"

/* ───────────────── The simulated network ───────────────── */

#define LISTEN_FD     100
#define UP_FD         200
#define QUERIES       12
#define PACKETS_MAX   64
#define UPSTREAM_NBO  htonl(0x01010101u)   /* pick_upstream()'s fallback */
#define STRANGER_NBO  htonl(0xCB007107u)

int64_t stub_now_us = 1000000;

typedef struct {
    int64_t  at_us;          /* arrival time; 0 = consumed */
    uint32_t from_nbo;
    int      len;
    uint8_t  data[128];
} packet_t;

static prop_rng_t *g_rng;
static packet_t    g_net[PACKETS_MAX];
static int         g_net_count;
static int64_t     g_rcvtimeo_us;
static int         g_left;                 /* queries still to hand out */
static uint8_t     g_q[128];               /* the query being served */
static int         g_qlen;
static int64_t     g_sent_us;              /* when it went upstream */
static int64_t     g_answer_us;            /* when its answer arrives, 0 = lost */
static int         g_replies;              /* replies the client got for it */
static bool        g_wrong;                /* a client got somebody else's answer */
static bool        g_missed;               /* an answer in time never reached the client */
static void       *g_rbuf;                 /* the worker's buffer: it never frees it */
static jmp_buf     g_done;

static void net_add(int64_t at_us, uint32_t from_nbo, const uint8_t *data, int len)
{
    if (g_net_count == PACKETS_MAX) return;
    packet_t *p = &g_net[g_net_count++];
    p->at_us = at_us;
    p->from_nbo = from_nbo;
    p->len = len;
    memcpy(p->data, data, (size_t)len);
}

/* A query for one of a few short names, so names repeat and the cache and the
 * "same question again" cases are reached. */
static int make_query(uint8_t *q)
{
    static const uint8_t tail[] = { 3, 'c', 'o', 'm', 0, 0, 1, 0, 1 };
    memset(q, 0, 12);
    /* Few distinct ids: a client may reuse one for another question. */
    q[0] = 0x12;
    q[1] = (uint8_t)prop_u32_below(g_rng, 4);
    q[2] = 0x01;    /* RD */
    q[5] = 1;       /* QDCOUNT */
    q[12] = 1;
    q[13] = (uint8_t)('a' + prop_u32_below(g_rng, 6));
    memcpy(q + 14, tail, sizeof tail);
    return 14 + (int)sizeof tail;
}

static int make_answer(uint8_t *a, const uint8_t *q, int qlen)
{
    static const uint8_t rr[] = { 0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 0, 2, 1 };
    memcpy(a, q, (size_t)qlen);
    a[2] = 0x81; a[3] = 0x80;   /* QR, RD, RA, NOERROR */
    a[7] = 1;                   /* ANCOUNT */
    memcpy(a + qlen, rr, sizeof rr);
    /* A server may hand the name back in another case (RFC 4343). */
    if (prop_u32_below(g_rng, 4) == 0) a[13] = (uint8_t)(a[13] - 'a' + 'A');
    return qlen + (int)sizeof rr;
}

static bool same_question(const uint8_t *a, const uint8_t *b)
{
    return (a[13] | 0x20) == (b[13] | 0x20);
}

/* ───────────────── What the worker calls ───────────────── */

static void query_finished(void)
{
    if (g_qlen == 0) return;
    /* lwIP timeouts are whole milliseconds, so the last one may be cut short. */
    bool in_time = g_answer_us != 0 && g_answer_us <= g_sent_us + 3499 * 1000;
    if (g_replies > 1) g_wrong = true;
    if (in_time && g_replies == 0) g_missed = true;
}

static int sim_socket(int domain, int type, int proto)
{
    (void)domain; (void)type; (void)proto;
    return UP_FD;
}

static int sim_close(int fd)
{
    (void)fd;
    g_net_count = 0;   /* what was still on its way to this port is lost */
    g_answer_us = 0;
    return 0;
}

static int sim_setsockopt(int fd, int level, int opt, const void *val, socklen_t len)
{
    (void)fd; (void)level; (void)len;
    if (opt == SO_RCVTIMEO) {
        const struct timeval *tv = val;
        g_rcvtimeo_us = (int64_t)tv->tv_sec * 1000000 + tv->tv_usec;
        if (g_rcvtimeo_us < 1000) abort();   /* lwIP counts ms: 0 waits for ever */
    }
    return 0;
}

static ssize_t sim_sendto(int fd, const void *data, size_t len, int flags,
                          const struct sockaddr *to, socklen_t tolen)
{
    (void)flags; (void)to; (void)tolen;
    if (fd == LISTEN_FD) {
        const uint8_t *a = data;
        g_replies++;
        if (len < 14 || a[0] != g_q[0] || a[1] != g_q[1] || !same_question(a, g_q)) g_wrong = true;
        return (ssize_t)len;
    }

    g_sent_us = stub_now_us;
    g_answer_us = 0;
    uint8_t a[128];
    int alen = make_answer(a, data, (int)len);
    if (prop_u32_below(g_rng, 6) != 0) {                /* else lost */
        /* Mostly quick, sometimes after the worker gave up. */
        int64_t delay = prop_u32_below(g_rng, 3) ? prop_u32_below(g_rng, 300000)
                                                 : prop_u32_below(g_rng, 9000000);
        g_answer_us = stub_now_us + 1 + delay;
        net_add(g_answer_us, UPSTREAM_NBO, a, alen);
    }
    if (prop_u32_below(g_rng, 4) == 0) {                /* a stranger, or a runt */
        bool runt = prop_bool(g_rng);
        a[13] = 'z';
        net_add(stub_now_us + 1 + prop_u32_below(g_rng, 300000),
                runt ? UPSTREAM_NBO : STRANGER_NBO, a, runt ? (int)prop_u32_below(g_rng, 12) : alen);
    }
    return (ssize_t)len;
}

static ssize_t sim_recvfrom(int fd, void *buf, size_t cap, int flags,
                            struct sockaddr *from, socklen_t *fromlen)
{
    (void)fd; (void)flags;
    packet_t *next = NULL;
    for (int i = 0; i < g_net_count; i++)
        if (g_net[i].at_us && (!next || g_net[i].at_us < next->at_us)) next = &g_net[i];

    if (!next || next->at_us > stub_now_us + g_rcvtimeo_us) {
        stub_now_us += g_rcvtimeo_us;
        errno = EAGAIN;
        return -1;
    }
    if (next->at_us > stub_now_us) stub_now_us = next->at_us;
    next->at_us = 0;
    if (from) {
        struct sockaddr_in sa = { .sin_family = AF_INET, .sin_port = htons(53),
                                  .sin_addr.s_addr = next->from_nbo };
        memcpy(from, &sa, sizeof sa);
        *fromlen = sizeof sa;
    }
    size_t n = (size_t)next->len < cap ? (size_t)next->len : cap;
    memcpy(buf, next->data, n);
    return (ssize_t)n;
}

static void *sim_malloc(size_t n, uint32_t caps)
{
    void *p = heap_caps_malloc(n, caps);
    if (n == 1024) g_rbuf = p;   /* DNS_RELAY_BUF_SIZE: only worker_task asks for it */
    return p;
}

static BaseType_t sim_queue_receive(QueueHandle_t q, void *item, TickType_t wait);

#define socket           sim_socket
#define close            sim_close
#define setsockopt       sim_setsockopt
#define sendto           sim_sendto
#define recvfrom         sim_recvfrom
#define heap_caps_malloc sim_malloc
#define xQueueReceive    sim_queue_receive
#ifdef DNS_RELAY_SRC
#include DNS_RELAY_SRC
#else
#include "../../components/dns_relay/dns_relay.c"
#endif
#undef heap_caps_malloc

/* Hands the worker one query after another, then leaves its endless loop. */
static BaseType_t sim_queue_receive(QueueHandle_t q, void *item, TickType_t wait)
{
    (void)q; (void)wait;
    query_finished();
    if (g_left-- == 0) longjmp(g_done, 1);

    stub_now_us += prop_u32_below(g_rng, 4000000);   /* the router idles a while */
    dns_work_t *w = heap_caps_malloc(sizeof *w, MALLOC_CAP_SPIRAM);
    if (!w) abort();
    memset(w, 0, sizeof *w);
    w->qlen = g_qlen = make_query(w->q);
    memcpy(g_q, w->q, (size_t)g_qlen);
    g_replies = 0;
    *(dns_work_t **)item = w;
    return pdTRUE;
}

/* ───────────────── The properties ───────────────── */

static void run_worker(prop_rng_t *r)
{
    g_rng = r;
    g_net_count = 0;
    g_left = QUERIES;
    g_qlen = 0;
    g_wrong = g_missed = false;
    s_listen_sock = LISTEN_FD;
    for (int i = 0; i < DNS_CACHE_ENTRIES; i++) s_cache[i].expiry_us = 0;
    if (setjmp(g_done) == 0) worker_task(NULL);
    free(g_rbuf);
    g_rbuf = NULL;
}

/* A client only ever gets the answer to the question it asked, at most once. */
static bool prop_answer_matches_question(prop_rng_t *r)
{
    run_worker(r);
    prop_check(!g_wrong);
    return true;
}

/* An answer that arrives within the timeout is delivered, whatever else
 * (a late answer, a stranger's packet, a runt) came in before it. */
static bool prop_timely_answer_delivered(prop_rng_t *r)
{
    run_worker(r);
    prop_check(!g_missed);
    return true;
}

/* Every cached answer is stored under its own question. */
static bool prop_cache_holds_own_answer(prop_rng_t *r)
{
    run_worker(r);
    for (int i = 0; i < DNS_CACHE_ENTRIES; i++) {
        const dns_cache_entry_t *e = &s_cache[i];
        if (e->expiry_us == 0) continue;
        prop_check(e->resp_len >= 14);
        prop_check((e->resp[13] | 0x20) == (e->key[1] | 0x20));
    }
    return true;
}

int main(void)
{
    (void)prop_text;   /* prop.h defines it for text-driven properties */
    dns_relay_init();   /* allocates the cache; the stubs start no tasks */
    PROP_RUN("dns_answer_matches_question", prop_answer_matches_question);
    PROP_RUN("dns_timely_answer_delivered", prop_timely_answer_delivered);
    PROP_RUN("dns_cache_holds_own_answer", prop_cache_holds_own_answer);
    return prop_report();
}
