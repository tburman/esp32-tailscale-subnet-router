/* Host test for main/captive_logic.c. Run: tools/host_tests/run.sh
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <string.h>

#include "captive_logic.h"

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { s_failed++; \
    printf("FAIL %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

static captive_probe_result_t classify(const char *resp, char *url, size_t size)
{
    return captive_classify(resp, strlen(resp), url, size);
}

static void test_classify(void)
{
    char u[CAPTIVE_URL_MAX];

    CHECK(classify("HTTP/1.1 204 No Content\r\n\r\n", u, sizeof u) == CAPTIVE_PROBE_ONLINE);
    CHECK(classify("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n", u, sizeof u) == CAPTIVE_PROBE_ONLINE);
    CHECK(classify("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n0123456789", u, sizeof u) == CAPTIVE_PROBE_PORTAL);
    CHECK(u[0] == '\0');

    CHECK(classify("HTTP/1.0 302 Found\r\nServer: x\r\nlocation:  http://10.0.0.1:3990/login?mac=aa&u=b \r\n\r\n<a>",
                   u, sizeof u) == CAPTIVE_PROBE_PORTAL);
    CHECK(strcmp(u, "http://10.0.0.1:3990/login?mac=aa&u=b") == 0);

    CHECK(classify("HTTP/1.1 511 Network Authentication Required\r\n\r\n", u, sizeof u) == CAPTIVE_PROBE_PORTAL);
    CHECK(classify("HTTP/1.1 503 Busy\r\n\r\n", u, sizeof u) == CAPTIVE_PROBE_FAILED);
    CHECK(classify("HTTP/1.1 404 Not Found\r\n\r\n", u, sizeof u) == CAPTIVE_PROBE_FAILED);

    /* Not HTTP, short or cut off. */
    CHECK(classify("", u, sizeof u) == CAPTIVE_PROBE_FAILED);
    CHECK(classify("HTTP/1.1 20", u, sizeof u) == CAPTIVE_PROBE_FAILED);
    CHECK(classify("SSH-2.0-OpenSSH_9.9", u, sizeof u) == CAPTIVE_PROBE_FAILED);
    CHECK(classify("HTTP/1.1 302 Found\r\nLocation: http://a.example/x", u, sizeof u) == CAPTIVE_PROBE_PORTAL);
    CHECK(u[0] == '\0');   /* the rest of the URL may be missing */

    /* A Location in the body is not a header. */
    classify("HTTP/1.1 302 Found\r\nServer: x\r\n\r\nLocation: http://body.example/\r\n", u, sizeof u);
    CHECK(u[0] == '\0');
}

/* openNDS packs the whole session into the redirect, 633 characters on a real
 * network. */
static void test_long_portal_url(void)
{
    char want[700], resp[1024], u[CAPTIVE_URL_MAX];
    int n = snprintf(want, sizeof want, "http://status.client:2050/opennds_preauth/?fas=");
    memset(want + n, 'A', sizeof want - 1 - n);
    want[sizeof want - 1] = '\0';
    snprintf(resp, sizeof resp, "HTTP/1.1 307 Temporary Redirect\r\nConnection: close\r\n"
             "Location: %s\r\nContent-Length: 1024\r\n\r\n", want);
    CHECK(classify(resp, u, sizeof u) == CAPTIVE_PROBE_PORTAL);
    CHECK(strcmp(u, want) == 0);

    captive_logic_t l;
    captive_logic_init(&l, false);
    captive_logic_uplink(&l, true);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, u, false, 0);
    CHECK(strcmp(l.portal_url, want) == 0);
}

static void test_unsafe_urls(void)
{
    static const char *const bad[] = {
        "javascript:alert(1)", "/login", "//host/login", "ftp://host/", "http://", "http:///x",
        "http://h/\"onclick=x", "http://h/<script>", "http://h/a b", "http://h/\x01", "http://h/\xc3\xa9",
    };
    char u[CAPTIVE_URL_MAX], resp[256];
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        snprintf(resp, sizeof resp, "HTTP/1.1 302 Found\r\nLocation: %s\r\n\r\n", bad[i]);
        CHECK(classify(resp, u, sizeof u) == CAPTIVE_PROBE_PORTAL);
        if (u[0]) { s_failed++; printf("FAIL accepted unsafe URL: %s\n", u); }
    }
    /* Too long for the buffer: dropped, never truncated into another URL. */
    char small[16];
    CHECK(classify("HTTP/1.1 302 F\r\nLocation: http://host.example/login\r\n\r\n", small, sizeof small)
          == CAPTIVE_PROBE_PORTAL);
    CHECK(small[0] == '\0');
}

static void test_sign_in_flow(void)
{
    captive_logic_t l;
    captive_logic_init(&l, true);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "http://p/", false, 0);
    CHECK(l.state == CAPTIVE_OFFLINE && !l.window_open);   /* late probe, no link */

    captive_logic_uplink(&l, true);
    CHECK(l.state == CAPTIVE_CHECKING && !l.window_open);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "http://p/", false, 1000);
    CHECK(l.state == CAPTIVE_PORTAL && l.window_open);
    CHECK(strcmp(l.portal_url, "http://p/") == 0);

    captive_logic_probe(&l, CAPTIVE_PROBE_FAILED, "", false, 2000);
    CHECK(l.state == CAPTIVE_PORTAL && l.window_open);     /* one lost probe */

    captive_logic_probe(&l, CAPTIVE_PROBE_ONLINE, "", false, 3000);
    CHECK(l.state == CAPTIVE_ONLINE && !l.window_open && !l.portal_url[0]);

    /* The session expires next day: a new episode gets a new window. */
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "http://p/", false, 90000000);
    CHECK(l.state == CAPTIVE_PORTAL && l.window_open);
}

static void test_window_is_bounded(void)
{
    captive_logic_t l;
    captive_logic_init(&l, true);
    captive_logic_uplink(&l, true);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, 0);
    captive_logic_tick(&l, CAPTIVE_WINDOW_MS - 1);
    CHECK(l.window_open);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, CAPTIVE_WINDOW_MS - 1);
    captive_logic_tick(&l, CAPTIVE_WINDOW_MS);
    CHECK(!l.window_open);                                 /* probes do not extend it */
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, CAPTIVE_WINDOW_MS + 1);
    CHECK(!l.window_open);                                 /* and do not reopen it */
    captive_logic_probe(&l, CAPTIVE_PROBE_FAILED, "", false, CAPTIVE_WINDOW_MS + 2);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, CAPTIVE_WINDOW_MS + 3);
    CHECK(!l.window_open);                                 /* nor after a gap */
    CHECK(captive_logic_open(&l, CAPTIVE_WINDOW_MS + 4) && l.window_open);
}

static void test_manual_control(void)
{
    captive_logic_t l;
    captive_logic_init(&l, false);
    CHECK(!captive_logic_open(&l, 0));                     /* no uplink */
    captive_logic_uplink(&l, true);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, 0);
    CHECK(l.state == CAPTIVE_PORTAL && !l.window_open);    /* auto off: ask first */

    CHECK(captive_logic_open(&l, 10) && l.window_open);
    captive_logic_close(&l);
    CHECK(!l.window_open);

    /* Portal that lets the probe host through: "online" keeps the window. */
    captive_logic_probe(&l, CAPTIVE_PROBE_ONLINE, "", false, 20);
    captive_logic_open(&l, 30);
    captive_logic_probe(&l, CAPTIVE_PROBE_ONLINE, "", false, 40);
    CHECK(l.window_open);

    /* Moving to another network revokes it. */
    captive_logic_uplink(&l, false);
    CHECK(!l.window_open && l.state == CAPTIVE_OFFLINE);
    captive_logic_uplink(&l, true);
    CHECK(!l.window_open);

    /* Closing an automatic window by hand sticks until the uplink changes. */
    captive_logic_init(&l, true);
    captive_logic_uplink(&l, true);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, 0);
    captive_logic_close(&l);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, 10);
    CHECK(!l.window_open);
    captive_logic_probe(&l, CAPTIVE_PROBE_ONLINE, "", false, 20);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, 30);
    CHECK(!l.window_open);
    captive_logic_uplink(&l, true);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, 40);
    CHECK(l.window_open);
}

/* A window opened by hand ends with the sign-in, whatever the state was. */
static void test_manual_window_ends_online(void)
{
    captive_logic_t l;
    captive_logic_init(&l, false);
    captive_logic_uplink(&l, true);
    captive_logic_probe(&l, CAPTIVE_PROBE_FAILED, "", false, 0);
    CHECK(l.state == CAPTIVE_NO_INTERNET);
    captive_logic_open(&l, 10);
    captive_logic_probe(&l, CAPTIVE_PROBE_ONLINE, "", false, 20);
    CHECK(l.state == CAPTIVE_ONLINE && !l.window_open);

    /* Opened while online, then the portal shows up and is dealt with. */
    captive_logic_open(&l, 30);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, 40);
    CHECK(l.window_open);
    captive_logic_probe(&l, CAPTIVE_PROBE_ONLINE, "", false, 50);
    CHECK(!l.window_open);
}

static void test_tunnel_up_blocks_auto(void)
{
    captive_logic_t l;
    captive_logic_init(&l, true);
    captive_logic_uplink(&l, true);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", true, 0);
    CHECK(l.state == CAPTIVE_PORTAL && !l.window_open);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, 10);
    CHECK(l.window_open);                                  /* tunnel lost: now it may */
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", true, 20);
    CHECK(!l.window_open);                                 /* and back: it closes */

    /* A window opened by hand is left alone. */
    captive_logic_open(&l, 30);
    captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", true, 40);
    CHECK(l.window_open);
}

/* A hostile network alternates verdicts and drops the link for a day. */
static void test_auto_windows_are_limited(void)
{
    captive_logic_t l;
    captive_logic_init(&l, true);
    int64_t open_ms = 0, worst = 0, hour_open = 0;
    const int64_t step = 5000;
    for (int64_t t = 0; t < 24LL * CAPTIVE_AUTO_PERIOD_MS; t += step) {
        if (t % CAPTIVE_AUTO_PERIOD_MS == 0) hour_open = 0;
        if (t % 60000 == 0) captive_logic_uplink(&l, true);
        captive_logic_probe(&l, (t / step) % 2 ? CAPTIVE_PROBE_ONLINE : CAPTIVE_PROBE_PORTAL, "", false, t);
        captive_logic_tick(&l, t);
        if (l.window_open) { open_ms += step; hour_open += step; }
        if (hour_open > worst) worst = hour_open;
    }
    CHECK(open_ms > 0);
    CHECK(worst <= CAPTIVE_AUTO_MAX * CAPTIVE_WINDOW_MS);
    CHECK(open_ms <= 24LL * CAPTIVE_AUTO_MAX * CAPTIVE_WINDOW_MS);

    /* Same, holding each window open for as long as it lasts. */
    captive_logic_init(&l, true);
    int opened = 0;
    for (int64_t t = 0; t < CAPTIVE_AUTO_PERIOD_MS; t += step) {
        bool was = l.window_open;
        if (!was) captive_logic_uplink(&l, true);
        captive_logic_probe(&l, CAPTIVE_PROBE_PORTAL, "", false, t);
        if (!was && l.window_open) opened++;
        captive_logic_tick(&l, t);
    }
    CHECK(opened == CAPTIVE_AUTO_MAX);
}

int main(void)
{
    test_classify();
    test_long_portal_url();
    test_unsafe_urls();
    test_sign_in_flow();
    test_window_is_bounded();
    test_manual_control();
    test_manual_window_ends_online();
    test_tunnel_up_blocks_auto();
    test_auto_windows_are_limited();
    if (s_failed) { printf("%d check(s) failed\n", s_failed); return 1; }
    printf("captive_logic: all checks passed\n");
    return 0;
}
