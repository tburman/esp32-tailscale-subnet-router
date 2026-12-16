/* On-board status LED (WS2812 on the devkit) driven through the RMT TX
 * peripheral.
 *
 * The pin is a Kconfig default with an NVS override
 * (STATUS_LED_NVS_KEY, -1 = disabled); the web UI writes the override.
 * The pattern shown is chosen by status_led_pattern() in
 * status_led_logic.c from the uplink / tunnel state. A reboot applies
 * a pin change.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* NVS key holding the runtime pin override (int32, -1 = off). */
#define STATUS_LED_NVS_KEY "led_gpio"

/* Configured pin: the NVS override when set, else CONFIG_STATUS_LED_GPIO.
 * -1 means the LED is disabled. A change applies at the next boot. */
int status_led_gpio(void);

/* Pin the LED task is driving now, or -1 when it is off (disabled,
 * invalid pin, or RMT init failed). */
int status_led_active_gpio(void);

/* True for -1 (off) or a usable output pin: 0..48 without the
 * flash / octal-PSRAM range 26..37. */
bool status_led_gpio_valid(int gpio);

/* Start the RMT driver and the pattern task. Call once from app_main.
 * Failures (bad pin, RMT init error) are logged once and the task exits
 * quietly — the LED never crashes or reboots the router. */
void status_led_init(void);

/* Last pattern the task applied, as "off" / "blink_red" / "red" /
 * "green", for GET /api/status. */
const char *status_led_state_name(void);

#ifdef __cplusplus
}
#endif
