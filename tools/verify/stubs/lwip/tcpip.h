/* Host stub of lwIP's tcpip.h: the synchronous callback API the route
 * supervisor uses.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"
#include "lwip/err.h"

typedef void (*tcpip_callback_fn)(void *ctx);

struct tcpip_callback_msg;

err_t tcpip_callback_wait(tcpip_callback_fn fn, void *ctx);
struct tcpip_callback_msg *tcpip_callbackmsg_new(tcpip_callback_fn fn, void *ctx);
err_t tcpip_callbackmsg_trycallback(struct tcpip_callback_msg *msg);
void tcpip_callbackmsg_delete(struct tcpip_callback_msg *msg);
