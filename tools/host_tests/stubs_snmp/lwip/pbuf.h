/* Host-test stub of lwIP's pbuf.h: just the fields the traffic hooks read.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

struct pbuf {
    struct pbuf *next;
    void *payload;
    uint16_t tot_len;
    uint16_t len;
    uint8_t type;
    uint8_t flags;
    uint16_t ref;
};
