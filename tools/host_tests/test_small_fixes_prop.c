/*
 * Property tests for past bugs in small functions that live inside files too
 * big to build on a PC (main.c, web_ui.c, ota.c, tailscale_mtu.c).
 *
 * run.sh copies each function out of the real source into small_fixes.inc at
 * build time (extract_fn), so this tests the shipped code and not a copy; a
 * function that is renamed or moved fails the build.
 */
#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prop.h"

/* ───────── What the extracted functions need from ESP-IDF and lwIP ───────── */

typedef int esp_err_t;
#define ESP_OK                      0
#define ESP_ERR_NOT_FOUND           0x105
#define ESP_ERR_HTTPD_RESULT_TRUNC  0x8003
#define ESP_LOGI(tag, ...) do { (void)(tag); if (0) printf(__VA_ARGS__); } while (0)

#undef strlcpy
#define strlcpy host_strlcpy
static size_t host_strlcpy(char *dst, const char *src, size_t size)
{
    size_t n = strlen(src);
    if (size) {
        size_t c = n < size ? n : size - 1;
        memcpy(dst, src, c);
        dst[c] = '\0';
    }
    return n;
}

/* In the order of ESP-IDF's wifi_auth_mode_t, which the driver compares by. */
typedef enum { WIFI_AUTH_OPEN, WIFI_AUTH_WEP, WIFI_AUTH_WPA_PSK, WIFI_AUTH_WPA2_PSK } wifi_auth_mode_t;
typedef struct {
    struct {
        struct { wifi_auth_mode_t authmode; } threshold;
        bool owe_enabled;
    } sta;
} wifi_config_t;
#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WPA2_PSK

typedef struct { const char *cookie; } httpd_req_t;
static int64_t g_now_us;
static int64_t esp_timer_get_time(void) { return g_now_us; }

/* As ESP-IDF: copies what fits, always terminated, and says when it was cut. */
static esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *r, const char *field, char *val, size_t size)
{
    (void)field;
    if (!r->cookie) return ESP_ERR_NOT_FOUND;
    return host_strlcpy(val, r->cookie, size) >= size ? ESP_ERR_HTTPD_RESULT_TRUNC : ESP_OK;
}

#define WEB_UI_SESSION_MAX        4
#define WEB_UI_SESSION_TOKEN_LEN  32
typedef struct {
    char     token[WEB_UI_SESSION_TOKEN_LEN * 2 + 1];
    uint64_t expires_us;
} web_session_t;
static web_session_t s_sessions[WEB_UI_SESSION_MAX];

typedef struct { int mj, mn, pt; char pre[24]; } ota_ver_t;

#include "tailscale_mtu.h"
struct netif { struct netif *next; char name[2]; uint16_t mtu; };
static struct netif *netif_list;
static int tailscale_enabled;
static const char *TAG = "test";
static ts_mtu_state_t s_state;
static uint16_t ap_mss_clamp, ap_pmtu;

#include "small_fixes.inc"

/* ───────── main.c: networks without a password can be joined ───────── */

static bool prop_wifi_floor(prop_rng_t *r)
{
    wifi_config_t cfg;
    memset(&cfg, (int)prop_u32_below(r, 2), sizeof cfg);
    bool no_password = prop_bool(r);
    wifi_auth_mode_t ap = (wifi_auth_mode_t)prop_u32_below(r, WIFI_AUTH_WPA2_PSK + 1);

    wifi_set_security_floor(&cfg, no_password);
    bool joins = ap >= cfg.sta.threshold.authmode;
    if (ap == WIFI_AUTH_OPEN) prop_check(joins == no_password);
    if (ap == WIFI_AUTH_WPA2_PSK) prop_check(joins);
    prop_check(cfg.sta.owe_enabled == no_password);
    return true;
}

/* ───────── web_ui.c: malformed BSSIDs are refused ───────── */

static bool prop_bssid(prop_rng_t *r)
{
    uint8_t mac[6], got[6];
    char s[32];
    for (int i = 0; i < 6; i++) mac[i] = (uint8_t)prop_u32(r);
    snprintf(s, sizeof s, prop_bool(r) ? "%02x:%02x:%02x:%02x:%02x:%02x" : "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    prop_check(parse_debug_bssid(s, got) && memcmp(mac, got, 6) == 0);

    /* One character changed, dropped or added. */
    size_t at = prop_u32_below(r, 17);
    switch (prop_u32_below(r, 3)) {
    case 0: s[at] = "gG -+x:.0aF\t"[prop_u32_below(r, 12)]; break;
    case 1: memmove(s + at, s + at + 1, strlen(s + at)); break;
    default: strcat(s, prop_bool(r) ? "0" : " "); break;
    }
    bool valid = strlen(s) == 17;
    for (size_t i = 0; valid && i < 17; i++)
        valid = i % 3 == 2 ? s[i] == ':' : isxdigit((unsigned char)s[i]) != 0;
    prop_check(parse_debug_bssid(s, got) == valid);
    return true;
}

/* ───────── web_ui.c: other cookies must not log the operator out ───────── */

static void random_token(prop_rng_t *r, char out[65])
{
    for (int i = 0; i < 64; i++) out[i] = "0123456789abcdef"[prop_u32_below(r, 16)];
    out[64] = '\0';
}

/* The browser sends every cookie it holds for the host, in any order: other
 * apps on the same address share them, whatever the port. */
static size_t add_other_cookie(prop_rng_t *r, char *jar, size_t len, size_t cap)
{
    static const char *const names[] = { "theme", "_ga", "old_ts_session", "nts_session", "ts_session2", "sid" };
    char value[70], one[100];
    random_token(r, value);
    if (prop_bool(r)) value[prop_u32_below(r, 64)] = '\0';
    int n = snprintf(one, sizeof one, "%s%s=%s", len ? "; " : "", names[prop_u32_below(r, 6)], value);
    if (len + (size_t)n >= cap) return len;
    memcpy(jar + len, one, (size_t)n + 1);
    return len + (size_t)n;
}

static bool prop_session_cookie(prop_rng_t *r)
{
    char jar[1024] = "", token[65];
    size_t len = 0;
    g_now_us = 1000000;
    for (int i = 0; i < WEB_UI_SESSION_MAX; i++) {
        random_token(r, s_sessions[i].token);
        s_sessions[i].expires_us = 2000000;
    }
    int slot = (int)prop_u32_below(r, WEB_UI_SESSION_MAX);
    int kind = (int)prop_u32_below(r, 5);   /* 0..2 good, 3 expired, 4 wrong token */
    memcpy(token, s_sessions[slot].token, sizeof token);
    if (kind == 3) s_sessions[slot].expires_us = 1000000;
    if (kind == 4) token[prop_u32_below(r, 64)] ^= 1;

    for (uint32_t n = prop_u32_below(r, 4); n > 0; n--) len = add_other_cookie(r, jar, len, sizeof jar);
    len += (size_t)snprintf(jar + len, sizeof jar - len, "%sts_session=%s", len ? "; " : "", token);
    bool complete = len <= 511;             /* the lookup reads 512 bytes */
    for (uint32_t n = prop_u32_below(r, 9); n > 0; n--) len = add_other_cookie(r, jar, len, sizeof jar);

    httpd_req_t req = { .cookie = jar };
    int got = session_find_for_req(&req);
    if (kind >= 3) prop_check(got == -1);
    else if (complete) prop_check(got == slot);
    return true;
}

/* A session is found only through a cookie named exactly ts_session. */
static bool prop_session_needs_its_name(prop_rng_t *r)
{
    char jar[128];
    g_now_us = 1;
    memset(s_sessions, 0, sizeof s_sessions);
    random_token(r, s_sessions[0].token);
    s_sessions[0].expires_us = 2;
    static const char *const names[] = { "old_ts_session", "ts_session2", "xts_session", "TS_SESSION" };
    snprintf(jar, sizeof jar, "%s=%s", names[prop_u32_below(r, 4)], s_sessions[0].token);
    httpd_req_t req = { .cookie = jar };
    prop_check(session_find_for_req(&req) == -1);

    /* And only with the whole token, nothing missing and nothing after it. */
    int keep = (int)prop_u32_below(r, 64);
    if (prop_bool(r)) snprintf(jar, sizeof jar, "ts_session=%.*s; a=b", keep, s_sessions[0].token);
    else snprintf(jar, sizeof jar, "ts_session=%s%c; a=b", s_sessions[0].token, "0a =,"[prop_u32_below(r, 5)]);
    prop_check(session_find_for_req(&req) == -1);

    req.cookie = NULL;
    prop_check(session_find_for_req(&req) == -1);
    return true;
}

/* ───────── ota.c: which release is newer ───────── */

typedef struct { int n[3]; int kind; int num; } ver_t;   /* kind 0 alpha, 1 beta, 2 rc, 3 final */

static void random_version(prop_rng_t *r, ver_t *v, char *s, size_t size)
{
    static const char *const pre[] = { "alpha", "beta", "rc" };
    for (int i = 0; i < 3; i++) v->n[i] = (int)prop_u32_below(r, i == 2 ? 50 : 3);
    v->kind = (int)prop_u32_below(r, 4);
    v->num = v->kind == 3 ? 0 : 1 + (int)prop_u32_below(r, 30);
    const char *dot = prop_bool(r) ? "v" : "";
    if (v->kind == 3) snprintf(s, size, "%s%d.%d.%d", dot, v->n[0], v->n[1], v->n[2]);
    else snprintf(s, size, "%s%d.%d.%d-%s%d", dot, v->n[0], v->n[1], v->n[2], pre[v->kind], v->num);
}

static int sign(int x) { return (x > 0) - (x < 0); }

static bool prop_version_order(prop_rng_t *r)
{
    ver_t a, b;
    char sa[48], sb[48];
    random_version(r, &a, sa, sizeof sa);
    random_version(r, &b, sb, sizeof sb);
    if (prop_bool(r)) {                     /* same release, other pre-release */
        memcpy(b.n, a.n, sizeof b.n);
        char tail[24] = "";
        const char *dash = strchr(sb, '-');
        if (dash) snprintf(tail, sizeof tail, "%.23s", dash);
        snprintf(sb, sizeof sb, "%d.%d.%d%s", b.n[0], b.n[1], b.n[2], tail);
    }
    int want = 0;
    for (int i = 0; i < 3 && !want; i++) want = sign(a.n[i] - b.n[i]);
    if (!want) want = sign(a.kind - b.kind);
    if (!want) want = sign(a.num - b.num);

    ota_ver_t va, vb;
    parse_version_ex(sa, &va);
    parse_version_ex(sb, &vb);
    prop_check(sign(version_cmp(&va, &vb)) == want);
    prop_check(sign(version_cmp(&vb, &va)) == -want);
    return true;
}

/* A release tag is text from the network: any bytes give some version, and the
 * order stays an order (no release can be newer than itself, or than one that
 * is newer than it), so a device cannot be sent round in circles. */
static bool prop_version_garbage(prop_rng_t *r)
{
    ota_ver_t v[3];
    for (int i = 0; i < 3; i++) {
        char s[40];
        size_t n = prop_u32_below(r, sizeof s);
        for (size_t k = 0; k < n; k++) s[k] = "0123019.--abv "[prop_u32_below(r, 14)];
        s[n] = '\0';
        parse_version_ex(s, &v[i]);
        prop_check(version_cmp(&v[i], &v[i]) == 0);
    }
    prop_check(sign(version_cmp(&v[0], &v[1])) == -sign(version_cmp(&v[1], &v[0])));
    if (version_cmp(&v[0], &v[1]) <= 0 && version_cmp(&v[1], &v[2]) <= 0)
        prop_check(version_cmp(&v[0], &v[2]) <= 0);
    return true;
}

/* ───────── tailscale_mtu.c: nothing bigger than the tunnel ───────── */

/* Clients are told sizes that fit: a full TCP segment, and a packet of the
 * size named in "fragmentation needed", both go through the tunnel interface,
 * which drops anything above its own MTU. */
static bool prop_mtu_fits(prop_rng_t *r)
{
    struct netif wg = { .name = { 'w', 'g' }, .mtu = (uint16_t)prop_u32(r) };
    uint16_t before = wg.mtu;
    netif_list = &wg;
    tailscale_enabled = prop_u32_below(r, 8) != 0;
    s_state.mode = prop_bool(r) ? TS_MTU_FIXED : TS_MTU_AUTO;
    s_state.fixed_mtu = (uint16_t)(prop_bool(r) ? prop_u32(r) : prop_u32_below(r, 1600));
    tailscale_mtu_update();

    if (!tailscale_enabled) {
        prop_check(ap_mss_clamp == 0 && ap_pmtu == 0 && wg.mtu == before);
        return true;
    }
    if (s_state.mode == TS_MTU_AUTO) prop_check(wg.mtu == 1280);   /* every peer's own MTU */
    prop_check(wg.mtu >= TS_MTU_MIN && wg.mtu <= TS_MTU_MAX);
    prop_check(ap_mss_clamp + 20 + 20 <= wg.mtu);
    prop_check(ap_pmtu <= wg.mtu);
    prop_check(ap_pmtu > 0 && ap_mss_clamp + 40 == wg.mtu);   /* and waste nothing */
    return true;
}

int main(void)
{
    PROP_RUN("wifi_floor_follows_password", prop_wifi_floor);
    PROP_RUN("debug_bssid_exact", prop_bssid);
    PROP_RUN("session_survives_other_cookies", prop_session_cookie);
    PROP_RUN("session_needs_its_own_cookie", prop_session_needs_its_name);
    PROP_RUN("version_order", prop_version_order);
    PROP_RUN("version_order_any_text", prop_version_garbage);
    PROP_RUN("mtu_told_to_clients_fits", prop_mtu_fits);
    return prop_report();
}
