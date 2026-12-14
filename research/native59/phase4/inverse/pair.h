/* SPDX-License-Identifier: Apache-2.0 */
#ifndef N59_P4_PAIR_H
#define N59_P4_PAIR_H
#include "inverse.h"

/* Same inputs as p4_chain_inverse. Use this larger workspace query. */
size_t p4_pair_bytes(uint32_t n, int workers);
int p4_pair_inverse(kolmo_crew *crew, int workers, const uint8_t *column,
                    uint32_t n, uint32_t step, const uint32_t *rows, size_t count,
                    uint8_t *output, void *work, size_t bytes);
#endif
