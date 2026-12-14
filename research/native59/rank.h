/* SPDX-License-Identifier: Apache-2.0
 * Fused BWT move-to-front ranks and runs. Trial blocks only, 1..128 MiB
 * (also supports short inputs). Buffers must be disjoint. */
#ifndef N59_RANK_H
#define N59_RANK_H
#include <stdint.h>
#include <stddef.h>
int rank_pack(const uint8_t *,size_t,uint8_t *,size_t,size_t *);
int rank_unpack(const uint8_t *,size_t,uint8_t *,size_t);
#endif
