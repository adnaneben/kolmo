/* SPDX-License-Identifier: Apache-2.0 */
#ifndef N59_P4_INVERSE_H
#define N59_P4_INVERSE_H
#include <stdint.h>
#include <stddef.h>
#include "par.h"

/* Same contract, workspace, sampling convention and validation as
 * phase3/chains/chains.h. Work must be 8-byte aligned. The column and
 * output may coincide. All other buffers are disjoint. Discard output
 * on any error. Positive requested workers are capped at 16. */
size_t p4_chain_bytes(uint32_t n, int workers);
int p4_chain_inverse(kolmo_crew *crew, int workers, const uint8_t *column,
                     uint32_t n, uint32_t step, const uint32_t *rows, size_t count,
                     uint8_t *output, void *work, size_t bytes);
#endif
