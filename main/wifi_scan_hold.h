/* Pause the STA reconnect loop so a WiFi scan can run. Defined in main.c.
 *
 * With no saved network in range the STA goes from one connect attempt
 * straight into the next, and esp_wifi_scan_start() refuses to run during one
 * (ESP_ERR_WIFI_STATE). That is the situation on arrival somewhere new, just
 * when the scan is needed to pick the local network.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>

/* Stop connecting until wifi_scan_hold_end(), or 10 s at most. Returns false,
 * changing nothing, when the uplink is connected. */
bool wifi_scan_hold_begin(void);

/* Resume connecting. Does nothing when no hold is active. */
void wifi_scan_hold_end(void);
