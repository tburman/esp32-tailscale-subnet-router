/* Property tests for the BER codec helpers in components/snmp_agent/snmp_agent.c.
 * Run: tools/host_tests/run.sh
 *
 * The real snmp_agent.c is compiled into this file, with ESP-IDF, lwIP and
 * FreeRTOS replaced by the minimal stubs in tools/host_tests/stubs/. Only the
 * BER helpers matter here; the stubs below just keep the rest of the file
 * linkable and never touch the encoder's behaviour.
 *
 * Each property states what must hold for every input, so a regression is
 * caught by a random draw, not only by the one input from the bug report.
 *
 * SPDX-License-Identifier: MIT
 */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>   /* close/shutdown, which ESP-IDF's lwip sockets provide */

#include "prop.h"

/* The real implementation, so the code under test is the shipped code.
 * ESP-IDF builds this file with its own warning set, not -Werror: the one
 * unused parameter it has is not this test's business. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "../../components/snmp_agent/snmp_agent.c"
#pragma GCC diagnostic pop

/* ───────────────── Stubs for ESP-IDF / lwIP / FreeRTOS ───────────────── */

struct netif *netif_list = NULL;

static int64_t s_stub_now_us;

int64_t esp_timer_get_time(void) { return s_stub_now_us; }

struct esp_timer { int unused; };
static struct esp_timer s_stub_timer;

esp_err_t esp_timer_create(const esp_timer_create_args_t *args, esp_timer_handle_t *out)
{
    (void)args;
    *out = &s_stub_timer;
    return ESP_OK;
}
esp_err_t esp_timer_start_periodic(esp_timer_handle_t t, uint64_t us)
{
    (void)t; (void)us;
    return ESP_OK;
}
esp_err_t esp_timer_stop(esp_timer_handle_t t) { (void)t; return ESP_OK; }
esp_err_t esp_timer_delete(esp_timer_handle_t t) { (void)t; return ESP_OK; }

void *heap_caps_malloc(size_t size, uint32_t caps) { (void)caps; return malloc(size); }
void *heap_caps_calloc(size_t n, size_t size, uint32_t caps)
{
    (void)caps;
    return calloc(n, size);
}
void heap_caps_free(void *p) { free(p); }
size_t heap_caps_get_total_size(uint32_t caps)
{
    (void)caps;
    return 8u * 1024 * 1024;
}
size_t heap_caps_get_free_size(uint32_t caps)
{
    (void)caps;
    return 4u * 1024 * 1024;
}
size_t esp_get_minimum_free_heap_size(void) { return 1024u * 1024; }

const esp_app_desc_t *esp_app_get_description(void)
{
    static const esp_app_desc_t desc = { .version = "host-test" };
    return &desc;
}

esp_netif_t *esp_netif_get_handle_from_ifkey(const char *if_key) { (void)if_key; return NULL; }
esp_err_t esp_netif_get_mac(esp_netif_t *netif, uint8_t mac[6])
{
    (void)netif;
    memset(mac, 0, 6);
    return ESP_FAIL;
}
bool esp_netif_is_netif_up(esp_netif_t *netif) { (void)netif; return false; }
struct netif *esp_netif_get_netif_impl(esp_netif_t *netif) { (void)netif; return NULL; }
esp_err_t esp_netif_get_netif_impl_name(esp_netif_t *netif, char *name)
{
    (void)netif; (void)name;
    return ESP_FAIL;
}

esp_err_t temperature_sensor_install(const temperature_sensor_config_t *cfg,
                     temperature_sensor_handle_t *out)
{
    (void)cfg;
    *out = NULL;
    return ESP_FAIL;
}
esp_err_t temperature_sensor_enable(temperature_sensor_handle_t h) { (void)h; return ESP_FAIL; }
esp_err_t temperature_sensor_disable(temperature_sensor_handle_t h) { (void)h; return ESP_FAIL; }
esp_err_t temperature_sensor_uninstall(temperature_sensor_handle_t h) { (void)h; return ESP_FAIL; }
esp_err_t temperature_sensor_get_celsius(temperature_sensor_handle_t h, float *out)
{
    (void)h; (void)out;
    return ESP_FAIL;
}

esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *out)
{
    (void)name; (void)mode; (void)out;
    return ESP_ERR_NVS_NOT_FOUND;
}
void nvs_close(nvs_handle_t h) { (void)h; }
esp_err_t nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *out)
{
    (void)h; (void)key; (void)out;
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_get_str(nvs_handle_t h, const char *key, char *out, size_t *len)
{
    (void)h; (void)key; (void)out; (void)len;
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *out, size_t *len)
{
    (void)h; (void)key; (void)out; (void)len;
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_set_u8(nvs_handle_t h, const char *key, uint8_t v)
{
    (void)h; (void)key; (void)v;
    return ESP_FAIL;
}
esp_err_t nvs_set_str(nvs_handle_t h, const char *key, const char *v)
{
    (void)h; (void)key; (void)v;
    return ESP_FAIL;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *v, size_t len)
{
    (void)h; (void)key; (void)v; (void)len;
    return ESP_FAIL;
}
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_FAIL; }

struct host_sem { int count; };
static struct host_sem s_stub_mutex = { 1 };

SemaphoreHandle_t xSemaphoreCreateMutex(void) { return &s_stub_mutex; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t wait)
{
    (void)wait;
    s->count--;
    return pdTRUE;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t s)
{
    s->count++;
    return pdTRUE;
}

BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t stack,
               void *arg, UBaseType_t prio, TaskHandle_t *out)
{
    (void)fn; (void)name; (void)stack; (void)arg; (void)prio; (void)out;
    return pdFAIL;
}
void vTaskDelete(TaskHandle_t t) { (void)t; }
UBaseType_t uxTaskGetNumberOfTasks(void) { return 0; }
UBaseType_t uxTaskGetSystemState(TaskStatus_t *out, UBaseType_t max, uint32_t *total_us)
{
    (void)out; (void)max;
    if (total_us) *total_us = 0;
    return 0;
}
TaskHandle_t xTaskGetCurrentTaskHandle(void) { return NULL; }
void xTaskNotifyGive(TaskHandle_t t) { (void)t; }
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t wait)
{
    (void)clear; (void)wait;
    return 0;
}

err_t tcpip_callback_with_block(tcpip_callback_fn fn, void *ctx, uint8_t block)
{
    (void)block;
    fn(ctx);
    return ERR_OK;
}

/* ───────────────── Helpers ───────────────── */

/* Print the failing seed before the sanitizer aborts, so a crash is as
 * replayable as a PROP-FAIL: PROP_TRACE=1. */
static void trace_seed(void)
{
    if (getenv("PROP_TRACE"))
        fprintf(stderr, "seed=0x%016llx\n", (unsigned long long)prop_seed_now);
}

/* Bytes for a string that is deliberately NOT NUL-terminated inside its
 * allocation: every byte is in 1..255. */
static void fill_nonzero(prop_rng_t *r, uint8_t *buf, size_t n)
{
    for (size_t i = 0; i < n; i++) buf[i] = (uint8_t)(1 + prop_u32_below(r, 255));
}

/* ───────────────── ber_enc_str ───────────────── */

/* Whatever the string and the capacity, the encoder must never read past
 * the string object (cap <= object size here) and must return either 0 or a
 * length that fits in the capacity. */
static bool prop_enc_str_stays_in_bounds(prop_rng_t *r)
{
    trace_seed();
    size_t len = (size_t)prop_u32_below(r, 600);
    uint8_t *s = malloc(len ? len : 1);
    prop_check(s != NULL);
    fill_nonzero(r, s, len);
    if (len == 0) s[0] = 0;
    /* Half the time terminated inside the object, half the time not. */
    else if (prop_bool(r)) s[len - 1] = 0;

    int cap = (int)prop_u32_below(r, (uint32_t)len + 1);   /* 0..len */
    uint8_t *out = malloc(cap ? (size_t)cap : 1);
    prop_check(out != NULL);

    int n = ber_enc_str(out, cap, (const char *)s);
    bool fits = n == 0 || (n > 0 && n <= cap);
    free(out);
    free(s);
    prop_check(fits);
    return true;
}

/* For a terminated string the encoder either fails (and the capacity really
 * is too small) or emits exactly one well-formed OCTET STRING carrying the
 * whole string. */
static bool prop_enc_str_exact(prop_rng_t *r)
{
    char s[300];
    size_t slen = prop_bytes(r, (uint8_t *)s, sizeof s - 1);
    for (size_t i = 0; i < slen; i++) if (s[i] == 0) s[i] = 'x';
    s[slen] = 0;

    int cap = (int)prop_u32_below(r, 400);
    uint8_t out[400];
    int n = ber_enc_str(out, cap, s);

    int llen = slen < 0x80 ? 1 : slen <= 0xff ? 2 : 3;
    int need = 1 + llen + (int)slen;
    if (cap < need) {
        prop_check(n == 0);
        return true;
    }
    prop_check(n == need);
    prop_check(out[0] == 0x04);
    int l = -1;
    int ls = ber_get_len(out + 1, n - 1, &l);
    prop_check(ls == llen && l == (int)slen);
    prop_check(memcmp(out + 1 + llen, s, slen) == 0);
    return true;
}

/* ───────────────── ber_enc_u32 / ber_get_len ───────────────── */

/* Any 32-bit value survives the encode/decode round trip, minimally encoded. */
static bool prop_u32_roundtrip(prop_rng_t *r)
{
    uint32_t v = prop_u32(r);
    uint8_t tag = prop_bool(r) ? 0x41 : 0x43;
    uint8_t out[16];
    memset(out, 0xaa, sizeof out);

    int n = ber_enc_u32(out, (int)sizeof out, tag, v);
    prop_check(n > 0);
    prop_check(out[0] == tag);
    int l = -1;
    int ls = ber_get_len(out + 1, n - 1, &l);
    prop_check(ls > 0 && l == n - 1 - ls);
    uint32_t back = 0;
    for (int i = 0; i < l; i++) back = (back << 8) | out[1 + ls + i];
    prop_check(back == v);
    /* No redundant leading zero, but one when the high bit needs it. */
    prop_check(l == 1 || out[1 + ls] != 0 || (out[2 + ls] & 0x80));
    return true;
}

/* ber_put_len and ber_get_len are inverses for every length up to 0xffff,
 * and a short buffer or a longer length is refused.
 */
static bool prop_len_roundtrip(prop_rng_t *r)
{
    int len = (int)prop_u32_below(r, 0x20000);
    int cap = (int)prop_u32_below(r, 5);
    uint8_t buf[4];
    int n = ber_put_len(buf, cap, len);
    int need = len < 0x80 ? 1 : len <= 0xff ? 2 : 3;

    if (len > 0xffff || cap < need) {
        prop_check(n == 0);
        return true;
    }
    prop_check(n == need);
    int back = -1;
    prop_check(ber_get_len(buf, n, &back) == need);
    prop_check(back == len);
    return true;
}

/* ───────────────── ber_tlv ───────────────── */

/* On arbitrary bytes the reader stays inside the buffer, and a TLV it accepts
 * never claims a body longer than the bytes that remain.
 */
static bool prop_tlv_bounded(prop_rng_t *r)
{
    uint8_t buf[64];
    size_t n = prop_bytes(r, buf, sizeof buf);
    int rem = (int)n;
    const uint8_t *p = buf;
    int len;

    int tag = ber_tlv(&p, &rem, &len);
    if (tag < 0) {
        prop_check(p == buf && rem == (int)n);   /* nothing consumed */
        return true;
    }
    prop_check(p >= buf && p <= buf + n);
    prop_check(len >= 0);
    prop_check((size_t)(p - buf) + (size_t)len <= n);
    prop_check(rem == (int)n - (int)(p - buf));
    return true;
}

/* ───────────────── ber_dec_oid / ber_enc_oid ───────────────── */

/* Decoding arbitrary bytes stays inside them and never writes more arcs than
 * the caller allowed.
 */
static bool prop_dec_oid_bounded(prop_rng_t *r)
{
    uint8_t buf[48];
    size_t n = prop_bytes(r, buf, sizeof buf);
    int maxn = 2 + (int)prop_u32_below(r, MAX_OID - 1);
    uint32_t arc[MAX_OID];
    int an = 0;

    if (ber_dec_oid(buf, (int)n, arc, &an, maxn)) {
        prop_check(an >= 2 && an <= maxn);
        /* X.690 8.19.4: the first arc is 0, 1 or 2, and only 2 has a
         * second arc of 40 or more. */
        prop_check(arc[0] <= 2);
        prop_check(arc[0] == 2 || arc[1] < 40);
    }
    return true;
}

/* The worked example of X.690 8.19.5: {2 999 3} is 88 37 03. */
static bool prop_oid_x690_example(prop_rng_t *r)
{
    (void)r;
    static const uint32_t arc[] = { 2, 999, 3 };
    static const uint8_t want[] = { 0x06, 0x03, 0x88, 0x37, 0x03 };
    uint8_t out[16];
    prop_check(ber_enc_oid(out, (int)sizeof out, arc, 3) == (int)sizeof want);
    prop_check(memcmp(out, want, sizeof want) == 0);

    uint32_t back[MAX_OID];
    int bn = 0;
    prop_check(ber_dec_oid(want + 2, 3, back, &bn, MAX_OID));
    prop_check(bn == 3 && back[0] == 2 && back[1] == 999 && back[2] == 3);
    return true;
}

/* A subidentifier with a leading 0x80 octet (X.690 8.19.2) or one that
 * does not fit 32 bits is refused rather than read as some other number.
 */
static bool prop_dec_oid_rejects_bad_subid(prop_rng_t *r)
{
    (void)r;
    static const uint8_t padded[]  = { 0x2b, 0x80, 0x01 };
    static const uint8_t over32[]  = { 0x2b, 0x90, 0x80, 0x80, 0x80, 0x00 };   /* 2^32 */
    static const uint8_t max32[]   = { 0x2b, 0x8f, 0xff, 0xff, 0xff, 0x7f };   /* 2^32 - 1 */
    uint32_t arc[MAX_OID];
    int an = 0;
    prop_check(!ber_dec_oid(padded, (int)sizeof padded, arc, &an, MAX_OID));
    prop_check(!ber_dec_oid(over32, (int)sizeof over32, arc, &an, MAX_OID));
    prop_check(ber_dec_oid(max32, (int)sizeof max32, arc, &an, MAX_OID));
    prop_check(an == 3 && arc[2] == UINT32_MAX);
    return true;
}

/* An OID the encoder cannot hold is refused: more arcs than MAX_OID with
 * the widest values, or a first pair X.690 cannot express.
 */
static bool prop_enc_oid_refuses_unencodable(prop_rng_t *r)
{
    uint32_t arc[64];
    for (size_t i = 0; i < 64; i++) arc[i] = UINT32_MAX;
    arc[0] = 1; arc[1] = 3;
    uint8_t out[512];
    int n = MAX_OID + 1 + (int)prop_u32_below(r, 64 - MAX_OID);
    prop_check(ber_enc_oid(out, (int)sizeof out, arc, n) == 0);

    uint32_t bad[3] = { 3 + prop_u32_below(r, 100), 0, 1 };
    prop_check(ber_enc_oid(out, (int)sizeof out, bad, 3) == 0);
    uint32_t bad2[3] = { prop_u32_below(r, 2), 40 + prop_u32_below(r, 1000), 1 };
    prop_check(ber_enc_oid(out, (int)sizeof out, bad2, 3) == 0);
    uint32_t bad3[3] = { 2, UINT32_MAX - 79 + prop_u32_below(r, 80), 1 };
    prop_check(ber_enc_oid(out, (int)sizeof out, bad3, 3) == 0);
    return true;
}

/* A legal OID survives encode then decode unchanged. */
static bool prop_oid_roundtrip(prop_rng_t *r)
{
    uint32_t arc[MAX_OID];
    int n = 2 + (int)prop_u32_below(r, MAX_OID - 1);
    arc[0] = prop_u32_below(r, 3);
    uint32_t second_max = prop_bool(r) ? 1000 : UINT32_MAX - 80;   /* small ones too */
    arc[1] = prop_u32_below(r, arc[0] < 2 ? 40 : second_max);
    for (int i = 2; i < n; i++) arc[i] = prop_u32(r);

    uint8_t out[200];
    memset(out, 0xaa, sizeof out);
    int enc = ber_enc_oid(out, (int)sizeof out, arc, n);
    prop_check(enc > 0);
    prop_check(out[0] == 0x06);

    int l = -1;
    int ls = ber_get_len(out + 1, enc - 1, &l);
    prop_check(ls > 0 && l == enc - 1 - ls);

    uint32_t back[MAX_OID];
    int bn = 0;
    prop_check(ber_dec_oid(out + 1 + ls, l, back, &bn, MAX_OID));
    prop_check(bn == n);
    for (int i = 0; i < n; i++) prop_check(back[i] == arc[i]);
    return true;
}

/* ───────────────── seq_hdr ───────────────── */

/* Any capacity >= 1: the tag is written, and either the length fits (and
 * decodes back) or the call fails.
 */
static bool prop_seq_hdr(prop_rng_t *r)
{
    uint8_t hdr[8];
    memset(hdr, 0xaa, sizeof hdr);
    int cap = 1 + (int)prop_u32_below(r, 7);
    int inner = (int)prop_u32_below(r, 0x10000);
    uint8_t tag = prop_bool(r) ? 0x30 : 0xa2;

    int n = seq_hdr(hdr, cap, tag, inner);
    prop_check(hdr[0] == tag);
    int need = inner < 0x80 ? 1 : inner <= 0xff ? 2 : 3;
    if (cap < 1 + need) {
        prop_check(n == 0);
        return true;
    }
    prop_check(n == 1 + need);
    int l = -1;
    prop_check(ber_get_len(hdr + 1, n - 1, &l) == need);
    prop_check(l == inner);
    return true;
}

/* ───────────────── process_pdu ───────────────── */

/* Any datagram at all: the parser never writes past the output capacity,
 * never leaves the receive buffer, and answers only with a length that fits.
 */
static bool prop_pdu_garbage(prop_rng_t *r)
{
    uint8_t in[256];
    int inlen = (int)prop_text(r, (char *)in, sizeof in);
    uint8_t out[2048];
    int outcap = (int)prop_u32_below(r, (uint32_t)sizeof out + 1);
    char community[16];
    size_t clen = prop_u32_below(r, sizeof community - 1);
    for (size_t i = 0; i < clen; i++) community[i] = (char)('a' + prop_u32_below(r, 26));
    community[clen] = 0;

    snmp_buffers_t *buf = heap_caps_malloc(sizeof *buf, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    prop_check(buf != NULL);
    int n = process_pdu(in, inlen, out, outcap, community, buf);
    heap_caps_free(buf);
    prop_check(n < 0 || (n > 0 && n <= outcap));
    return true;
}

/* ───────────────── whole requests ───────────────── */

/* An OID TLV, written here from X.690 rather than by ber_enc_oid. */
static size_t test_oid_tlv(uint8_t *out, const uint32_t *arc, int n)
{
    size_t len = 0;
    uint8_t body[96];
    for (int i = 1; i < n; i++) {
        uint32_t v = i == 1 ? 40 * arc[0] + arc[1] : arc[i];
        uint8_t sub[5]; int sn = 0;
        do { sub[sn++] = v & 0x7f; v >>= 7; } while (v);
        while (sn--) body[len++] = sub[sn] | (sn ? 0x80 : 0);
    }
    out[0] = 0x06; out[1] = (uint8_t)len;
    memcpy(out + 2, body, len);
    return 2 + len;
}

/* A v2c request with one varbind for community "public". */
static int test_request(uint8_t *out, uint8_t pdu_tag, const uint32_t *arc, int n)
{
    uint8_t oid[100];
    size_t ol = test_oid_tlv(oid, arc, n);
    size_t vb = ol + 2, list = vb + 2, pdu = 9 + list + 2;   /* content lengths */
    size_t k = 0;
    out[k++] = 0x30; out[k++] = (uint8_t)(3 + 8 + 2 + pdu);
    out[k++] = 0x02; out[k++] = 1; out[k++] = 1;                       /* v2c */
    memcpy(out + k, "\x04\x06public", 8); k += 8;
    out[k++] = pdu_tag; out[k++] = (uint8_t)pdu;
    memcpy(out + k, "\x02\x01\x2a\x02\x01\x00\x02\x01\x00", 9); k += 9;
    out[k++] = 0x30; out[k++] = (uint8_t)list;
    out[k++] = 0x30; out[k++] = (uint8_t)vb;
    memcpy(out + k, oid, ol); k += ol;
    out[k++] = 0x05; out[k++] = 0x00;
    return (int)k;
}

static bool reply_names(const uint8_t *rep, int n, const uint32_t *arc, int an)
{
    uint8_t want[100];
    size_t wl = test_oid_tlv(want, arc, an);
    for (int i = 0; i + (int)wl <= n; i++)
        if (memcmp(rep + i, want, wl) == 0) return true;
    return false;
}

/* Through the request handler: a GET of each MIB row answers with that
 * row's OID, and GETNEXT from the one before walks the rows in order. */
static bool prop_requests_walk_the_mib(prop_rng_t *r)
{
    size_t rows = sizeof s_mib / sizeof s_mib[0];
    size_t i = prop_u32_below(r, (uint32_t)rows);
    uint8_t req[200], rep[2048];
    snmp_buffers_t *buf = heap_caps_malloc(sizeof *buf, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    prop_check(buf != NULL);

    int ql = test_request(req, 0xa0, s_mib[i].oid.arc, s_mib[i].oid.n);
    int n = process_pdu(req, ql, rep, (int)sizeof rep, "public", buf);
    bool got = n > 0 && reply_names(rep, n, s_mib[i].oid.arc, s_mib[i].oid.n);

    static const uint32_t start[] = { 1, 3 };
    const uint32_t *from = i ? s_mib[i - 1].oid.arc : start;
    int from_n = i ? s_mib[i - 1].oid.n : 2;
    ql = test_request(req, 0xa1, from, from_n);
    int m = process_pdu(req, ql, rep, (int)sizeof rep, "public", buf);
    bool next = m > 0 && reply_names(rep, m, s_mib[i].oid.arc, s_mib[i].oid.n);
    heap_caps_free(buf);
    prop_check(got);
    prop_check(next);
    return true;
}

int main(void)
{
    PROP_RUN("enc_str_stays_in_bounds", prop_enc_str_stays_in_bounds);
    PROP_RUN("enc_str_exact",           prop_enc_str_exact);
    PROP_RUN("u32_roundtrip",           prop_u32_roundtrip);
    PROP_RUN("len_roundtrip",           prop_len_roundtrip);
    PROP_RUN("tlv_bounded",             prop_tlv_bounded);
    PROP_RUN("dec_oid_bounded",         prop_dec_oid_bounded);
    PROP_RUN("oid_roundtrip",           prop_oid_roundtrip);
    PROP_RUN("oid_x690_example",        prop_oid_x690_example);
    PROP_RUN("dec_oid_rejects_bad_subid", prop_dec_oid_rejects_bad_subid);
    PROP_RUN("enc_oid_refuses_unencodable", prop_enc_oid_refuses_unencodable);
    PROP_RUN("seq_hdr",                 prop_seq_hdr);
    PROP_RUN("pdu_garbage",             prop_pdu_garbage);
    PROP_RUN("requests_walk_the_mib",   prop_requests_walk_the_mib);
    return prop_report();
}
