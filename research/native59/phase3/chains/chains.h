/* SPDX-License-Identifier: Apache-2.0 */
#ifndef N59_P3_CHAINS_H
#define N59_P3_CHAINS_H
#include <stddef.h>
#include <stdint.h>
#include "par.h"

/* One-based suffix ranks, including primary at index 0. The terminal rank
 * is implicitly zero. Length <= 128 MiB. Step must be a power of two,
 * <= 2^27, with at most 256 rows. Invalid queries return SIZE_MAX. */
uint32_t p3_row_step(uint32_t n);
size_t p3_row_count(uint32_t n,uint32_t step);
int p3_rows(const uint32_t *sa,uint32_t n,uint32_t step,uint32_t *rows,size_t count);

/* Workers must be positive and are capped at 16. Pass an idle, exclusively
 * owned crew, or NULL for sequential use. The column and output can be
 * identical. All other buffers are disjoint. The workspace is 8-byte
 * aligned malloc storage. No internal allocations. Discard output on error.
 * Invalid arguments or inconsistent chains return -1, success returns 0. */
size_t p3_chain_bytes(uint32_t n,int workers);
int p3_chain_inverse(kolmo_crew *crew,int workers,const uint8_t *column,
                     uint32_t n,uint32_t step,const uint32_t *rows,size_t count,
                     uint8_t *output,void *work,size_t bytes);
#endif
