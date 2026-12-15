/* Captive-portal support: detect a hotel-style sign-in page on the uplink and
 * let AP clients reach it.
 *
 * With an exit node selected, client traffic only ever leaves through the
 * tunnel, and the tunnel cannot come up until somebody has signed in. While a
 * "sign-in window" is open the route hook sends client traffic straight out
 * of the uplink instead. The window closes when the portal lets us through or
 * after CAPTIVE_WINDOW_MS.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "captive_logic.h"

#define CAPTIVE_PROBE_URL_MAX 128

typedef struct {
    captive_state_t state;
    bool            window_open;
    uint32_t        window_left_s;
    bool            window_full_term;  /* opened while online: runs to its end */
    bool            auto_window;
    bool            tunnel_up;     /* as of the latest check */
    uint32_t        checks;        /* checks finished since boot */
    char            portal_url[CAPTIVE_URL_MAX];       /* "" when unknown */
    char            probe_url[CAPTIVE_PROBE_URL_MAX];  /* "" = built-in probes */
} captive_info_t;

/* Load settings and start the probe task. Call once, before WiFi starts. */
void captive_portal_init(void);

/* From the WiFi event handler: uplink got an address / lost the link. */
void captive_portal_uplink(bool up);

/* True while client traffic may leave outside the tunnel. Lock-free; called
 * per packet from the route hook. */
bool captive_portal_bypass_active(void);

void captive_portal_get(captive_info_t *out);

bool captive_portal_open(void);      /* false without an uplink */
void captive_portal_close(void);
void captive_portal_recheck(void);

esp_err_t captive_portal_set_auto(bool on);
/* "" restores the built-in probes. Otherwise a plain http:// URL that answers
 * 204. ESP_ERR_INVALID_ARG if it does not parse. */
esp_err_t captive_portal_set_probe_url(const char *url);
