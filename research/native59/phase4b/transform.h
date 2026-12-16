/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P4B_TRANSFORM_H
#define KOLMO_P4B_TRANSFORM_H
#include <stdint.h>
enum { B4_MAX=128<<20 };
int b4_sa(const uint8_t *, int32_t *, int, int);
/* b4_forward(src, out, order, n, step, rows, threads). order is n+1 words
 * of scratch. out may equal src, or may be the order buffer itself, as the
 * Phase 4D column path passes it: the column pass reads word i before it
 * writes byte j <= i+1, so it overwrites only words it has consumed. ASan
 * cannot see a violation of this inside one allocation; transform_test.c
 * compares that path with the oracle column. Other overlaps are undefined. */
int b4_forward(const uint8_t *, uint8_t *, int32_t *, int, int, int32_t *, int);
int b4_inverse(const uint8_t *, uint8_t *, int32_t *, int, int, const int32_t *, int);
#endif
