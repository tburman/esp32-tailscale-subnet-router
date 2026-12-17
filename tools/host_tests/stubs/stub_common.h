/* Shared bits of the ESP-IDF host stubs (tools/host_tests/stubs).
 *
 * Only what components/dns_relay/dns_relay.c includes and calls is declared
 * here; the parser/cache code under test is the real source, so the stubs
 * stay as thin as possible.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

typedef int esp_err_t;
#define ESP_OK   0
#define ESP_FAIL (-1)
