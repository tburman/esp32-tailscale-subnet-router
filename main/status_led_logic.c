/* Status-LED decision logic — see status_led_logic.h.
 *
 * SPDX-License-Identifier: MIT
 */
#include "status_led_logic.h"

status_led_pattern_t status_led_pattern(bool uplink_connected, bool tunnel_up)
{
    if (!uplink_connected) return STATUS_LED_BLINK_RED;
    if (!tunnel_up) return STATUS_LED_RED;
    return STATUS_LED_GREEN;
}

const char *status_led_pattern_name(status_led_pattern_t pattern)
{
    switch (pattern) {
    case STATUS_LED_BLINK_RED: return "blink_red";
    case STATUS_LED_RED:       return "red";
    case STATUS_LED_GREEN:     return "green";
    default:                   return "off";
    }
}
