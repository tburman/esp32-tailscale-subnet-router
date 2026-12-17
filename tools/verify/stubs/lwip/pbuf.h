/* Host stub of lwIP's pbuf.h.
 *
 * The pbuf is a flat buffer in this harness (packet bytes follow the
 * struct in the same allocation), which is enough for the parsers under
 * test that only read p->payload[0..p->len).
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"
#include "lwip/err.h"

struct pbuf {
    struct pbuf *next;
    void  *payload;
    u16_t tot_len;
    u16_t len;
    u16_t ref;
};

void pbuf_free(struct pbuf *p);
