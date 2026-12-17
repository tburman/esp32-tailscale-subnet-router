/* Host-test stub of lwIP's tcpip.h: callbacks run inline.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

#include "lwip/netif.h"

#define ERR_OK 0

typedef void (*tcpip_callback_fn)(void *ctx);

err_t tcpip_callback_with_block(tcpip_callback_fn fn, void *ctx, uint8_t block);
