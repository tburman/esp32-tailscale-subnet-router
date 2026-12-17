/* Host stub of lwIP's arch.h (byte order + integer typedefs).
 *
 * The target is an ESP32-S3 (little endian), and so is every machine this
 * harness runs on; lwip_htonl() is therefore the identity, spelled out so
 * the harness does not depend on that being true by accident.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

typedef uint8_t  u8_t;
typedef int8_t   s8_t;
typedef uint16_t u16_t;
typedef int16_t  s16_t;
typedef uint32_t u32_t;
typedef int32_t  s32_t;
typedef uintptr_t mem_ptr_t;

#define LWIP_PLATFORM_BYTESWAP 0
/* The hosts this runs on are little-endian, like the ESP32. */
#define PP_HTONS(x) ((u16_t)((((x) & 0xFFu) << 8) | (((x) >> 8) & 0xFFu)))
#define PP_NTOHS(x) PP_HTONS(x)
#define PP_HTONL(x) ((u32_t)((((x) & 0xFFu) << 24) | (((x) & 0xFF00u) << 8) | (((x) >> 8) & 0xFF00u) | (((x) >> 24) & 0xFFu)))
#define PP_NTOHL(x) PP_HTONL(x)
