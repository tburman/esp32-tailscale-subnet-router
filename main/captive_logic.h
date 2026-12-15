/* Captive-portal decision logic: what a probe answer means, and when AP
 * clients may bypass the exit node to reach a sign-in page.
 *
 * Plain C with no ESP-IDF dependency, so tools/host_tests can run it on a PC.
 * captive_portal.c owns the sockets, the task and the locking around it.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Portals pack client, gateway and original address into the redirect: openNDS
 * alone sends over 600 characters. */
#define CAPTIVE_URL_MAX 1024

/* Longest time one sign-in window stays open. The window lets client traffic
 * leave outside the tunnel, so it must end by itself even when nobody
 * finishes the sign-in. */
#define CAPTIVE_WINDOW_MS (10 * 60 * 1000)

/* Windows that may open by themselves in any hour, across reconnects. A
 * network can fake a portal, an all-clear or a disconnect as often as it
 * likes; without a limit it could keep the bypass open for good. */
#define CAPTIVE_AUTO_MAX       3
#define CAPTIVE_AUTO_PERIOD_MS (60 * 60 * 1000)

typedef enum {
    CAPTIVE_OFFLINE = 0,   /* no uplink address */
    CAPTIVE_CHECKING,      /* uplink is up, no verdict yet */
    CAPTIVE_ONLINE,        /* the probe got the answer it expects */
    CAPTIVE_PORTAL,        /* something answered in place of the probe host */
    CAPTIVE_NO_INTERNET,   /* nothing usable answered */
} captive_state_t;

typedef enum {
    CAPTIVE_PROBE_FAILED = 0,
    CAPTIVE_PROBE_ONLINE,
    CAPTIVE_PROBE_PORTAL,
} captive_probe_result_t;

typedef struct {
    captive_state_t state;
    bool            auto_window;       /* open a window when a portal is found */
    bool            auto_window_used;  /* one automatic window per portal episode */
    bool            auto_declined;     /* closed by hand: none until the uplink changes */
    int64_t         auto_started_ms[CAPTIVE_AUTO_MAX];  /* ring of the latest ones */
    int             auto_next;         /* oldest slot of that ring */
    bool            window_open;
    bool            opened_while_online;
    bool            opened_automatically;
    int64_t         window_ends_ms;
    char            portal_url[CAPTIVE_URL_MAX];  /* "" = portal gave no usable redirect */
} captive_logic_t;

/* Classify the raw HTTP response to a generate_204 request. `len` bytes of
 * `resp` are valid, no NUL needed. On CAPTIVE_PROBE_PORTAL, url_out receives
 * the redirect target if it is a well-formed absolute http(s) URL, else "". */
captive_probe_result_t captive_classify(const char *resp, size_t len,
                                        char *url_out, size_t url_size);

void captive_logic_init(captive_logic_t *l, bool auto_window);

/* The uplink got an address (true) or lost its link (false). */
void captive_logic_uplink(captive_logic_t *l, bool up);

/* Feed one probe verdict. Ignored while offline: a probe can finish after
 * the link it ran on has gone. While tunnel_up no window opens by itself:
 * the network evidently lets the tunnel through. */
void captive_logic_probe(captive_logic_t *l, captive_probe_result_t r,
                         const char *url, bool tunnel_up, int64_t now_ms);

/* Manual window control. Opening fails without an uplink. */
bool captive_logic_open(captive_logic_t *l, int64_t now_ms);
void captive_logic_close(captive_logic_t *l);

/* Close the window once its time is up. */
void captive_logic_tick(captive_logic_t *l, int64_t now_ms);

const char *captive_state_name(captive_state_t s);
