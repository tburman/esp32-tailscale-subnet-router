/* Model check of the packet helpers and the cache in
 * components/dns_relay/dns_relay.c. Run: tools/verify/run.sh
 *
 * Packets are any bytes; LEN is the length of the query, run.sh goes through
 * them. It also gives this harness a copy of the source (DNS_SRC) with smaller
 * tables, as 256 cache slots of 1024 bytes are too much for the solver, and
 * with the hash replaced by any function at all.
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "verify.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "dns_relay.h"

/* ── platform shims ──────────────────────────────────────────────── */

static int s_mutex;

SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (SemaphoreHandle_t)&s_mutex; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t t) { (void)s; (void)t; return pdTRUE; }
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) { (void)s; return pdTRUE; }

static int64_t s_now;
int64_t esp_timer_get_time(void) { return s_now; }

esp_netif_t *esp_netif_get_handle_from_ifkey(const char *k) { (void)k; return NULL; }
esp_err_t esp_netif_get_dns_info(esp_netif_t *n, esp_netif_dns_type_t t, esp_netif_dns_info_t *i)
{ (void)n; (void)t; (void)i; return ESP_FAIL; }

esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *h) { (void)name; (void)mode; *h = 0; return ESP_FAIL; }
void nvs_close(nvs_handle_t h) { (void)h; }
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_OK; }
esp_err_t nvs_get_u8(nvs_handle_t h, const char *k, uint8_t *o) { (void)h; (void)k; (void)o; return ESP_FAIL; }
esp_err_t nvs_set_u8(nvs_handle_t h, const char *k, uint8_t v) { (void)h; (void)k; (void)v; return ESP_OK; }
esp_err_t nvs_get_str(nvs_handle_t h, const char *k, char *o, size_t *l) { (void)h; (void)k; (void)o; (void)l; return ESP_FAIL; }
esp_err_t nvs_set_str(nvs_handle_t h, const char *k, const char *v) { (void)h; (void)k; (void)v; return ESP_OK; }
esp_err_t nvs_erase_key(nvs_handle_t h, const char *k) { (void)h; (void)k; return ESP_OK; }
esp_err_t nvs_flash_init(void) { return ESP_OK; }

QueueHandle_t xQueueCreate(UBaseType_t l, UBaseType_t sz) { (void)l; (void)sz; return (QueueHandle_t)&s_mutex; }
BaseType_t xQueueSend(QueueHandle_t q, const void *i, TickType_t t) { (void)q; (void)i; (void)t; return pdFALSE; }
BaseType_t xQueueReceive(QueueHandle_t q, void *i, TickType_t t) { (void)q; (void)i; (void)t; return pdFALSE; }
void vQueueDelete(QueueHandle_t q) { (void)q; }

BaseType_t xTaskCreateWithCaps(TaskFunction_t fn, const char *n, uint32_t st, void *a,
                              UBaseType_t p, TaskHandle_t *h, UBaseType_t caps)
{ (void)fn; (void)n; (void)st; (void)a; (void)p; (void)h; (void)caps; return pdFALSE; }

/* The socket layer is never reached by the properties below. */
int socket(int d, int t, int p) { (void)d; (void)t; (void)p; return -1; }
int bind(int s, const struct sockaddr *a, socklen_t l) { (void)s; (void)a; (void)l; return -1; }
int close(int s) { (void)s; return 0; }
int setsockopt(int s, int l, int o, const void *v, socklen_t n) { (void)s; (void)l; (void)o; (void)v; (void)n; return -1; }
ssize_t recvfrom(int s, void *b, size_t n, int f, struct sockaddr *a, socklen_t *l)
{ (void)s; (void)b; (void)n; (void)f; (void)a; (void)l; return -1; }
ssize_t sendto(int s, const void *b, size_t n, int f, const struct sockaddr *a, socklen_t l)
{ (void)s; (void)b; (void)n; (void)f; (void)a; (void)l; return -1; }

/* The hash, set by PROP 5 before each call. run.sh goes through all
 * combinations of slots, so it stands for any hash function. */
static uint32_t s_hash;
static uint32_t fnv1a(const uint8_t *d, int n) { (void)d; (void)n; return s_hash; }

#include DNS_SRC

/* ── properties ──────────────────────────────────────────────────── */

static uint8_t lower(uint8_t c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int main(void)
{
#if PROP <= 4 || PROP == 6
    /* Not initialised: any bytes. Exactly as long as the packet, so that one
     * byte too far is caught. */
    uint8_t p[LEN];
    const int len = LEN;
#endif
#if PROP == 3 || PROP == 4
    uint8_t r[RLEN];
    const int rlen = RLEN;
#endif

#if PROP == 1
    /* Bounds and pointer checks are on. */
    (void)dns_question_len(p, len);
    (void)dns_is_std_query(p, len);

#elif PROP == 6
    /* The answer's TTL, with any question length the query can have. */
    int qlen = nondet_u8();
    ASSUME(qlen >= 5 && qlen <= DNS_CACHE_KEY_MAX);
    uint32_t ttl = dns_resp_ttl(p, len, qlen);
    ASSERT(ttl == 0 || (ttl >= DNS_CACHE_TTL_MIN_S && ttl <= DNS_CACHE_TTL_MAX_S), "TTL out of range");

#elif PROP == 2
    /* A question is a terminated name, a type and a class, all inside. */
    int qlen = dns_question_len(p, len);
    ASSUME(qlen > 0);
    ASSERT(qlen >= 5 && qlen <= DNS_CACHE_KEY_MAX && 12 + qlen <= len, "the question does not fit");
    int i = 12;
    while (i < len && p[i]) i += 1 + p[i];
    ASSERT(i < len && i + 5 == 12 + qlen, "the name does not end where the type starts");

#elif PROP == 3
    /* Only the answer to this very question is taken for it. */
    ASSUME(dns_is_answer_to(p, len, r, rlen));
    ASSERT(r[0] == p[0] && r[1] == p[1] && (r[2] & 0x80), "another id, or a query");
    int qlen = dns_is_std_query(p, len) ? dns_question_len(p, len) : 0;
    ASSUME(qlen > 0);
    if (r[4] == 0 && r[5] == 0) {
        ASSERT((r[3] & 0x0F) != 0, "an answer without a question");
    } else {
        uint8_t i = nondet_u8();
        ASSUME(i >= 12 && i < 12 + qlen);
        ASSERT(i < rlen && lower(r[i]) == lower(p[i]), "the answer to another question");
    }

#elif PROP == 4
    /* ... and the right answer is never refused. */
    r[0] = p[0]; r[1] = p[1]; r[2] |= 0x80; r[4] = p[4]; r[5] = p[5];
    for (int i = 12; i < len; i++) r[i] = p[i];
    ASSUME(p[4] != 0 || p[5] != 0);
    ASSERT(dns_is_answer_to(p, len, r, rlen), "the right answer was refused");

#elif PROP == 5
    /* Cache: two answers stored, in two slots or in the same one. A lookup
     * returns the bytes stored last for exactly that question, or nothing. */
    static dns_cache_entry_t entries[DNS_CACHE_ENTRIES];
    /* Not initialised: any bytes. */
    uint8_t a[12 + DNS_KEY], b[12 + DNS_KEY], q[12 + DNS_KEY];
    uint8_t ra[DNS_RELAY_BUF_SIZE], rb[DNS_RELAY_BUF_SIZE], out[DNS_RELAY_BUF_SIZE];
    s_cache = entries;
    s_cache_mtx = (SemaphoreHandle_t)&s_mutex;
    int ka = nondet_u8(), kb = nondet_u8(), kq = nondet_u8(), la = nondet_u8(), lb = nondet_u8();
    ASSUME(ka >= 5 && ka <= DNS_CACHE_KEY_MAX && kb >= 5 && kb <= DNS_CACHE_KEY_MAX);
    ASSUME(kq >= 5 && kq <= DNS_CACHE_KEY_MAX);
    ASSUME(la >= 12 && la <= DNS_RELAY_BUF_SIZE && lb >= 12 && lb <= DNS_RELAY_BUF_SIZE);
    uint32_t ta = nondet_u32(), tb = nondet_u32();
    ASSUME(ta >= DNS_CACHE_TTL_MIN_S && ta <= DNS_CACHE_TTL_MAX_S);
    ASSUME(tb >= DNS_CACHE_TTL_MIN_S && tb <= DNS_CACHE_TTL_MAX_S);

    s_now = 1000000;
    s_hash = SLOT_A; cache_put(a, ka, ra, la, ta);
    s_hash = SLOT_B; cache_put(b, kb, rb, lb, tb);
    uint32_t later = nondet_u32();
    s_now += later;

    int out_len = -1;
    s_hash = SLOT_Q; bool hit = cache_get(q, kq, out, &out_len);
    bool is_a = kq == ka && memcmp(q + 12, a + 12, (size_t)ka) == 0;
    bool is_b = kq == kb && memcmp(q + 12, b + 12, (size_t)kb) == 0;
    /* Equal questions hash the same. */
    if (is_a) ASSUME(SLOT_Q == SLOT_A);
    if (is_b) ASSUME(SLOT_Q == SLOT_B);
    uint8_t i = nondet_u8();
    if (hit) {
        ASSERT(is_a || is_b, "the answer to another question");
        ASSERT(out_len == (is_b ? lb : la), "another length");
        ASSERT(out[0] == q[0] && out[1] == q[1], "not the client's id");
        ASSUME(i >= 2 && i < out_len);
        ASSERT(out[i] == (is_b ? rb[i] : ra[i]), "other bytes");
        ASSERT(later < (is_b ? tb : ta) * INT64_C(1000000), "an expired answer");
    } else {
        ASSERT(!is_b || later >= tb * INT64_C(1000000), "a fresh answer was not found");
    }
#else
#error "define PROP"
#endif

    REACHED();
    return 0;
}
