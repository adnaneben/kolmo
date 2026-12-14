/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P3_SORT_H
#define KOLMO_P3_SORT_H

#include <stddef.h>
#include <stdint.h>

/* Independent SA-IS forward transform, with KBWT's implicit terminal row.
 * Excludes the input, n-byte column and stack. SIZE_MAX above 128 MiB. */
size_t p3_sort_bytes(uint32_t n);

/* Buffers must be mutually disjoint. Work is 8-byte aligned malloc storage.
 * A zero work requirement allows NULL. Empty input permits NULL src and
 * column. Always supply primary. On success *primary is 1..n, or 0 for
 * empty input. Discard column on error. */
int p3_sort(const uint8_t *src, uint32_t n, uint8_t *column,
            uint32_t *primary, void *work, size_t bytes);
/* Optional sampled variant. The caller supplies ceil(n/step) disjoint
 * row slots, at most 256. step must be a power of two up to 2^27.
 * rows[0] is primary for n>0. */
int p3_sort_sampled(const uint8_t *src,uint32_t n,uint8_t *column,
                    uint32_t step,uint32_t *rows,size_t count,void *work,size_t bytes);
#endif
