/* SPDX-License-Identifier: Apache-2.0
 * Compile this standalone research variant instead of phase3/pipeline.c.
 * Uses the same workspace, sampled row and error contracts. N4 frames
 * are distinct from N3. No production codec identifier is assigned. */
#ifndef N59_P4_PARALLEL_H
#define N59_P4_PARALLEL_H
#include "../phase3/pipeline.h"
int p4_pack_crew(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written,
                 void *work,size_t bytes,unsigned coder,unsigned log,kolmo_crew *crew,int workers);
/* Include n+24 bytes of staging in addition to the automatic arena. */
size_t p4_compare_bytes(size_t n);
int p4_compare(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written,
               void *work,size_t bytes);
#endif
