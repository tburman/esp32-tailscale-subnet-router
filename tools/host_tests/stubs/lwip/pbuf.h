/* Host-test stub of lwIP's pbuf.h: just the fields the traffic hooks read.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

typedef enum {
    PBUF_RAM,
    PBUF_ROM,
    PBUF_REF,
    PBUF_POOL,
} pbuf_layer;

typedef enum {
    PBUF_TRANSPORT,
    PBUF_IP,
    PBUF_LINK,
    PBUF_RAW,
} pbuf_type;

struct pbuf {
    struct pbuf *next;
    void *payload;
    uint16_t tot_len;
    uint16_t len;
    uint8_t type;
    uint8_t flags;
    uint16_t ref;
};
