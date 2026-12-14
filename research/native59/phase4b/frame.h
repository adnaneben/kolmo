/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P4B_FRAME_H
#define KOLMO_P4B_FRAME_H
#include "transform.h"
#include <stddef.h>
enum { B4_SMALL, B4_LARGE, B4_AUTO, B4_COPY, B4_PREDICT, B4_MEAN };
enum { RAW, COLUMN, DIRECT_RUN, STATIC, DIFFERENCE, COPIED, COPIED_COLUMN, DELTA, MEAN };
/* Disjoint raw and encoded buffers. Caller supplies a trusted length.
 * Discard output on error. This is an isolated research format only. */
size_t b4_bound(size_t n);
size_t b4_pack(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads);
int b4_unpack(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads);
#endif
