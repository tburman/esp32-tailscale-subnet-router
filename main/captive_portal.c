/* Captive-portal detection and sign-in window. See captive_portal.h; the
 * decisions themselves live in captive_logic.c.
 *
 * SPDX-License-Identifier: MIT
 */
#include "captive_portal.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"   /* xTaskCreateWithCaps — PSRAM stack */
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/dns.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"

#include "dns_relay.h"
#include "microlink.h"
#include "nvs_params.h"
#include "tailscale_config.h"

static const char *TAG = "captive";

#define KEY_AUTO       "cp_auto"
#define KEY_PROBE_URL  "cp_url"

#define PROBE_TIMEOUT_MS      5000
#define PROBE_RESP_MAX        (CAPTIVE_URL_MAX + 2048)   /* redirect plus other headers */

/* Time between probes. Short while someone may be signing in, so the window
 * closes within seconds of success; long once online, where a probe only has
 * to notice an expired session. */
#define POLL_WINDOW_MS        5000
#define POLL_NOT_ONLINE_MS    15000
#define POLL_TUNNEL_DOWN_MS   20000
#define POLL_ONLINE_MS        120000

/* Two operators, so one blocked or broken host is not read as a portal. */
static const char *const s_builtin_probes[] = {
    "http://connectivitycheck.gstatic.com/generate_204",
    "http://cp.cloudflare.com/generate_204",
};

static SemaphoreHandle_t s_mux;
static TaskHandle_t      s_task;
static captive_logic_t   s_logic;                          /* under s_mux */
static char              s_probe_url[CAPTIVE_PROBE_URL_MAX]; /* under s_mux */
static uint32_t          s_uplink_epoch;                   /* under s_mux */
static bool              s_tunnel_up;                      /* under s_mux */
static uint32_t          s_checks;                         /* under s_mux */
static volatile bool     s_bypass;                         /* read per packet */
static volatile uint32_t s_bypass_ends_ms;                 /* ditto, low 32 bits */

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

/* Push the current decision to the route hook and the DNS relay. Call with
 * s_mux held after every change to s_logic. */
static void publish_locked(void)
{
    s_bypass_ends_ms = (uint32_t)s_logic.window_ends_ms;
    if (s_bypass != s_logic.window_open) {
        s_bypass = s_logic.window_open;
        ESP_LOGW(TAG, "sign-in window %s", s_bypass
                 ? "OPEN - client traffic leaves outside the tunnel" : "closed");
    }
    /* Portals usually work by answering DNS themselves, so a pinned resolver
     * has to step aside, unless the tunnel works and nobody asked for a
     * window. Those answers must not outlive the sign-in either. */
    bool portal = s_logic.window_open || (s_logic.state == CAPTIVE_PORTAL && !s_tunnel_up);
    dns_relay_set_captive(portal, portal || s_logic.state == CAPTIVE_CHECKING);
}

/* Checks the deadline itself: the task only gets to it between probes, which
 * can take most of a minute on a network that swallows DNS. */
bool captive_portal_bypass_active(void)
{
    return s_bypass && (int32_t)((uint32_t)now_ms() - s_bypass_ends_ms) < 0;
}

/* ───────────────────── Probe ───────────────────── */

typedef struct {
    char host[CAPTIVE_PROBE_URL_MAX];
    char port[6];
    char path[CAPTIVE_PROBE_URL_MAX];
} probe_target_t;

static bool parse_probe_url(const char *url, probe_target_t *t)
{
    static const char scheme[] = "http://";
    if (strncmp(url, scheme, sizeof scheme - 1) != 0) return false;
    for (const char *p = url; *p; p++) {
        if (*p <= 0x20 || *p >= 0x7F) return false;   /* also blocks header injection */
    }
    const char *host = url + sizeof scheme - 1;
    size_t auth_len = strcspn(host, "/");
    size_t host_len = strcspn(host, ":/");
    if (host_len == 0 || host_len >= sizeof t->host) return false;
    memcpy(t->host, host, host_len);
    t->host[host_len] = '\0';

    strcpy(t->port, "80");
    if (host_len < auth_len) {
        const char *p = host + host_len + 1;
        size_t port_len = auth_len - host_len - 1;
        if (port_len == 0 || port_len >= sizeof t->port || strspn(p, "0123456789") != port_len)
            return false;
        memcpy(t->port, p, port_len);
        t->port[port_len] = '\0';
        int n = atoi(t->port);
        if (n < 1 || n > 65535) return false;
    }
    strlcpy(t->path, host[auth_len] ? host + auth_len : "/", sizeof t->path);
    return true;
}

static void clear_dns_cb(void *arg) { (void)arg; dns_clear_cache(); }

/* Forget the router's own cached lookups: a portal's forged answer may carry an
 * hour-long TTL. Also aborts lookups in progress, so not for a working uplink. */
static void clear_own_dns(void) { tcpip_callback_wait(clear_dns_cb, NULL); }

/* Wait until the socket is ready or the deadline passes. */
static bool wait_sock(int s, bool for_write, int64_t deadline_ms)
{
    int64_t left = deadline_ms - now_ms();
    if (left <= 0) return false;
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(s, &fds);
    struct timeval tv = { .tv_sec = left / 1000, .tv_usec = (left % 1000) * 1000 };
    return select(s + 1, for_write ? NULL : &fds, for_write ? &fds : NULL, NULL, &tv) > 0;
}

/* One plain-HTTP GET. A raw socket because esp_http_client hides the parts
 * that matter here: answers that are not quite HTTP, and the redirect itself. */
static captive_probe_result_t probe_one(const char *url, char *resp,
                                        char *url_out, size_t url_size)
{
    url_out[0] = '\0';
    probe_target_t t;
    if (!parse_probe_url(url, &t)) return CAPTIVE_PROBE_FAILED;

    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM };
    struct addrinfo *ai = NULL;
    if (getaddrinfo(t.host, t.port, &hints, &ai) != 0 || !ai) return CAPTIVE_PROBE_FAILED;

    captive_probe_result_t result = CAPTIVE_PROBE_FAILED;
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) { freeaddrinfo(ai); return result; }

    /* Pin to the uplink: an answer that came through the tunnel says nothing
     * about the network we are sitting on. */
    struct ifreq ifr = {0};
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!sta || esp_netif_get_netif_impl_name(sta, ifr.ifr_name) != ESP_OK ||
        setsockopt(s, SOL_SOCKET, SO_BINDTODEVICE, &ifr, sizeof ifr) != 0) {
        goto out;
    }

    int64_t deadline = now_ms() + PROBE_TIMEOUT_MS;
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    if (connect(s, ai->ai_addr, ai->ai_addrlen) != 0) {
        int err = 0;
        socklen_t elen = sizeof err;
        if (errno != EINPROGRESS || !wait_sock(s, true, deadline) ||
            getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &elen) != 0 || err != 0) {
            goto out;
        }
    }

    int n = snprintf(resp, PROBE_RESP_MAX,
                     "GET %s HTTP/1.1\r\nHost: %s:%s\r\nUser-Agent: Mozilla/5.0\r\n"
                     "Cache-Control: no-cache\r\nConnection: close\r\n\r\n",
                     t.path, t.host, t.port);
    if (send(s, resp, n, 0) != n) goto out;

    /* Read until the headers are complete; the body does not matter. */
    size_t len = 0;
    while (len < PROBE_RESP_MAX - 1 && wait_sock(s, false, deadline)) {
        int r = recv(s, resp + len, PROBE_RESP_MAX - 1 - len, 0);
        if (r <= 0) break;
        len += (size_t)r;
        resp[len] = '\0';
        if (strstr(resp, "\r\n\r\n")) break;
    }
    result = captive_classify(resp, len, url_out, url_size);

out:
    close(s);
    freeaddrinfo(ai);
    return result;
}

/* One online answer wins. A portal verdict stands only when no probe host
 * contradicts it, because it lowers the tunnel-only protection. */
static captive_probe_result_t probe_all(const char *custom_url, char *resp,
                                        char *url_out, size_t url_size)
{
    if (custom_url[0]) return probe_one(custom_url, resp, url_out, url_size);

    captive_probe_result_t verdict = CAPTIVE_PROBE_FAILED;
    char url[CAPTIVE_URL_MAX];
    url_out[0] = '\0';
    for (size_t i = 0; i < sizeof s_builtin_probes / sizeof s_builtin_probes[0]; i++) {
        captive_probe_result_t r = probe_one(s_builtin_probes[i], resp, url, sizeof url);
        if (r == CAPTIVE_PROBE_ONLINE) return r;
        if (r == CAPTIVE_PROBE_PORTAL) {
            verdict = r;
            if (!url_out[0]) strlcpy(url_out, url, url_size);
        }
    }
    return verdict;
}

/* The portal just let us through. Everything that was waiting on the internet
 * is sitting in a back-off by now: wake it up. */
static void on_signed_in(void)
{
    dns_relay_flush_cache();
    clear_own_dns();
    if (esp_sntp_enabled()) esp_sntp_restart();
    for (int i = 0; i < 10; i++) {
        if (tailscale_lifecycle_try_acquire()) {
            microlink_t *ml = tailscale_get_microlink();
            if (ml) microlink_rebind(ml);
            tailscale_lifecycle_release();
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    ESP_LOGW(TAG, "tunnel busy, leaving the reconnect to its own retry");
}

/* The route supervisor holds the lifecycle lease for a moment every 2 s, so
 * a busy lease says nothing: retry for a second, then keep the last answer. */
static bool tunnel_is_up(void)
{
    static bool last = false;
    if (!tailscale_enabled) return last = false;
    for (int i = 0; i < 5; i++) {
        if (tailscale_lifecycle_try_acquire()) {
            last = tailscale_is_connected();
            tailscale_lifecycle_release();
            return last;
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    return last;
}

static uint32_t next_poll_ms(captive_state_t state, bool window_open, bool tunnel_up)
{
    if (window_open) return POLL_WINDOW_MS;
    if (state != CAPTIVE_ONLINE) return POLL_NOT_ONLINE_MS;
    return tailscale_enabled && !tunnel_up ? POLL_TUNNEL_DOWN_MS : POLL_ONLINE_MS;
}

static void captive_task(void *arg)
{
    char *resp = arg;
    static char url[CAPTIVE_URL_MAX];
    char probe_url[CAPTIVE_PROBE_URL_MAX];
    bool portal_seen = false;   /* since the last time we were online */

    for (;;) {
        xSemaphoreTake(s_mux, portMAX_DELAY);
        captive_logic_tick(&s_logic, now_ms());
        publish_locked();
        captive_state_t before = s_logic.state;
        uint32_t epoch = s_uplink_epoch;
        strlcpy(probe_url, s_probe_url, sizeof probe_url);
        xSemaphoreGive(s_mux);

        if (before == CAPTIVE_OFFLINE) {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }

        bool tunnel_up = tunnel_is_up();
        if (before != CAPTIVE_ONLINE && !tunnel_up) clear_own_dns();
        captive_probe_result_t r = probe_all(probe_url, resp, url, sizeof url);

        xSemaphoreTake(s_mux, portMAX_DELAY);
        /* The uplink changed underneath the probe: its answer is about the
         * previous network. */
        bool stale = epoch != s_uplink_epoch;
        if (!stale) {
            s_tunnel_up = tunnel_up;
            s_checks++;
            captive_logic_probe(&s_logic, r, url, tunnel_up, now_ms());
            captive_logic_tick(&s_logic, now_ms());
            publish_locked();
        }
        captive_state_t after = s_logic.state;
        bool window = s_logic.window_open;
        xSemaphoreGive(s_mux);
        if (stale) {
            portal_seen = false;
            continue;
        }

        if (after != before) {
            ESP_LOGW(TAG, "uplink: %s -> %s", captive_state_name(before), captive_state_name(after));
        }
        if (after == CAPTIVE_PORTAL) portal_seen = true;
        if (after == CAPTIVE_ONLINE && portal_seen) {
            portal_seen = false;
            if (!tunnel_up) on_signed_in();
        }

        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(next_poll_ms(after, window, tunnel_up)));
    }
}

/* ───────────────────── Public API ───────────────────── */

void captive_portal_init(void)
{
    if (s_task) return;

    uint8_t auto_window = 1;
    nvs_param_get_u8(KEY_AUTO, &auto_window);
    captive_logic_init(&s_logic, auto_window != 0);
    char *url = nvs_param_get_str(KEY_PROBE_URL);
    if (url) strlcpy(s_probe_url, url, sizeof s_probe_url);
    free(url);

    s_mux = xSemaphoreCreateMutex();
    char *resp = heap_caps_malloc(PROBE_RESP_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    /* PSRAM stack: the task never writes flash (settings are saved from the
     * web server's task). */
    if (!s_mux || !resp ||
        xTaskCreateWithCaps(captive_task, "captive", 8192, resp, 4, &s_task,
                            MALLOC_CAP_SPIRAM) != pdPASS) {
        ESP_LOGE(TAG, "init failed - no captive-portal support this boot");
        if (s_mux) vSemaphoreDelete(s_mux);
        heap_caps_free(resp);
        s_mux = NULL;
        s_task = NULL;
    }
}

static void wake_task(void) { if (s_task) xTaskNotifyGive(s_task); }

void captive_portal_uplink(bool up)
{
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    /* STA_DISCONNECTED repeats on every failed reconnect attempt. */
    bool changed = up || s_logic.state != CAPTIVE_OFFLINE;
    if (changed) {
        s_uplink_epoch++;
        s_tunnel_up = false;
        captive_logic_uplink(&s_logic, up);
        publish_locked();
    }
    xSemaphoreGive(s_mux);
    if (changed && up) dns_relay_flush_cache();   /* answers from another network */
    if (changed) wake_task();
}

void captive_portal_get(captive_info_t *out)
{
    memset(out, 0, sizeof *out);
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    int64_t left = s_logic.window_ends_ms - now_ms();
    out->state         = s_logic.state;
    out->window_open   = s_logic.window_open;
    out->window_left_s = (s_logic.window_open && left > 0) ? (uint32_t)(left / 1000) : 0;
    out->window_full_term = s_logic.window_open && s_logic.opened_while_online;
    out->auto_window   = s_logic.auto_window;
    out->tunnel_up     = s_tunnel_up;
    out->checks        = s_checks;
    strlcpy(out->portal_url, s_logic.portal_url, sizeof out->portal_url);
    strlcpy(out->probe_url, s_probe_url, sizeof out->probe_url);
    xSemaphoreGive(s_mux);
}

bool captive_portal_open(void)
{
    if (!s_mux) return false;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    bool ok = captive_logic_open(&s_logic, now_ms());
    publish_locked();
    xSemaphoreGive(s_mux);
    wake_task();
    return ok;
}

void captive_portal_close(void)
{
    if (!s_mux) return;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    captive_logic_close(&s_logic);
    publish_locked();
    xSemaphoreGive(s_mux);
    wake_task();
}

void captive_portal_recheck(void) { wake_task(); }

esp_err_t captive_portal_set_auto(bool on)
{
    if (!s_mux) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    s_logic.auto_window = on;
    xSemaphoreGive(s_mux);
    return nvs_param_set_u8(KEY_AUTO, on ? 1 : 0);
}

esp_err_t captive_portal_set_probe_url(const char *url)
{
    if (!s_mux) return ESP_ERR_INVALID_STATE;
    probe_target_t t;
    if (url[0] && (strlen(url) >= CAPTIVE_PROBE_URL_MAX || !parse_probe_url(url, &t)))
        return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(s_mux, portMAX_DELAY);
    strlcpy(s_probe_url, url, sizeof s_probe_url);
    xSemaphoreGive(s_mux);
    wake_task();
    return nvs_param_set_str(KEY_PROBE_URL, url);
}
