/* SPDX-License-Identifier: Apache-2.0
 * Independent, unstable research frames. Buffers disjoint. Caller provides
 * exact decoded length and 8-aligned malloc storage. Discard on error. */
#ifndef NATIVE_P3_PIPELINE_H
#define NATIVE_P3_PIPELINE_H
#include <stdint.h>
#include <stddef.h>
enum { P3_LIMIT=128u<<20, P3_HEADER=24 };
/* Filter 0 identity, 1 long references, 2 transpose with optional lane deltas,
 * 3 Phase 2 KLZP, 4 automatic. Coder 0 mixed, 1 fast, 2 Phase 2 fused,
 * 3 static rANS without BWT, 4 literal without BWT, 5 automatic fast,
 * 6 independently coded rANS lanes on filter 2, 7 automatic with mixing on
 * concentrated samples. log2_chunk 0 or 14..22.
 * Filters that decline either revert to identity or store. Store always
 * available at n+24. Compare the whole frame to external raw before routing. */
/* Tighter bounds for filter 4 and frames it emits. Larger explicit
 * development transforms can need the general bounds below. */
size_t p3_auto_enc_bytes(size_t n);
size_t p3_auto_dec_bytes(size_t n);
size_t p3_enc_bytes(size_t n);
/* Covers every recipe including sampled frames. */
size_t p3_dec_bytes(size_t n);
int p3_pack(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written,
            void *work,size_t bytes,unsigned filter,unsigned coder,unsigned log2_chunk);
int p3_unpack(const uint8_t *src,size_t len,uint8_t *dst,size_t n,void *work,size_t bytes);
/* Sampled jobs always use the automatic encoder bounds and fixed row
 * spacing independent of worker count. Decode with the sampled bound. */
#include "chains/chains.h"
size_t p3_sampled_dec_bytes(size_t n);
int p3_pack_sampled(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written,
                    void *work,size_t bytes,unsigned coder,unsigned log2_chunk);
int p3_unpack_crew(const uint8_t *src,size_t len,uint8_t *dst,size_t n,void *work,size_t bytes,
                   kolmo_crew *crew,int workers);
#endif
