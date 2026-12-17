/* Host stub of lwIP's def.h: byte order helpers.
 *
 * The host is little-endian like the ESP32-S3, so the macros are the
 * libc ones; on any other host the values would still be a permutation
 * of the same bytes, which is all the parsers under test assume.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>
#include <arpa/inet.h>
#include "lwip/arch.h"

#define htons(x) ((u16_t)htons((uint16_t)(x)))
#define ntohs(x) ((u16_t)ntohs((uint16_t)(x)))
#define htonl(x) ((u32_t)htonl((uint32_t)(x)))
#define ntohl(x) ((u32_t)ntohl((uint32_t)(x)))

#define lwip_htons(x) htons(x)
#define lwip_ntohs(x) ntohs(x)
#define lwip_htonl(x) htonl(x)
#define lwip_ntohl(x) ntohl(x)

#ifndef PP_HTONS
#define PP_HTONS(x) htons(x)
#define PP_NTOHS(x) ntohs(x)
#define PP_HTONL(x) htonl(x)
#define PP_NTOHL(x) ntohl(x)
#endif
