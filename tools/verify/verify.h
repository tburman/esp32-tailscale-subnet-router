/* Shared by the CBMC harnesses.
 *
 * CBMC predefines __CPROVER__ (with the trailing underscores). Anything else is
 * a build mistake that would turn every check into nothing, hence the #error.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef __CPROVER__
#error "these harnesses only mean something under cbmc"
#endif

#define ASSUME(c)      __CPROVER_assume(c)
#define ASSERT(c, msg) __CPROVER_assert(c, msg)

/* Built with -DCOVER this must FAIL: it shows that some input satisfies every
 * ASSUME, so that the proof is about something. run.sh does both. */
#ifdef COVER
#define REACHED() __CPROVER_assert(0, "reached")
#else
#define REACHED() do { } while (0)
#endif

uint8_t  nondet_u8(void);
uint16_t nondet_u16(void);
uint32_t nondet_u32(void);
int64_t  nondet_i64(void);
bool     nondet_bool(void);

/* cbmc 6.11's own memcpy() gets a copy of unknown length into a struct wrong:
 * the copied bytes do not arrive. Copy byte by byte instead. */
void *memcpy(void *d, const void *s, size_t n)
{
    for (size_t i = 0; i < n; i++) ((uint8_t *)d)[i] = ((const uint8_t *)s)[i];
    return d;
}
