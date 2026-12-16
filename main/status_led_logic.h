/* Status-LED decision logic: which pattern the on-board RGB LED shows
 * for a given uplink / tunnel state.
 *
 * Plain C with no ESP-IDF dependency, so tools/host_tests can run it on a
 * PC. status_led.c owns the RMT driver and the task that samples the two
 * flags.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>

typedef enum {
    STATUS_LED_OFF = 0,       /* pin disabled: LED stays dark */
    STATUS_LED_BLINK_RED,     /* no upstream IP yet */
    STATUS_LED_RED,           /* upstream up, tunnel down (or disabled) */
    STATUS_LED_GREEN,         /* tunnel up */
} status_led_pattern_t;

/* No uplink → blink red. Uplink without a tunnel → steady red, even
 * when Tailscale is switched off. Tunnel up → steady green. */
status_led_pattern_t status_led_pattern(bool uplink_connected, bool tunnel_up);

/* Wire format for GET /api/status: "off", "blink_red", "red", "green". */
const char *status_led_pattern_name(status_led_pattern_t pattern);
