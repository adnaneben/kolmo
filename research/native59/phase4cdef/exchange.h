/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P4X1_H
#define KOLMO_P4X1_H
#include <stdint.h>
#include <stddef.h>
enum { X4_HEADER=20, X4_MAX=128<<20, X4_RAW=-1, X4_MODEL=6 };
/* Caller supplies disjoint, non-null buffers and trusted raw length.
 * Discard output on failure. Heap queries exclude caller I/O, stacks,
 * runtime and allocator overhead. SIZE_MAX indicates invalid arguments. */
size_t x4_bound(size_t n);
/* Preferred caller capacity avoids staging when an inner stream expands. */
size_t x4_preferred(size_t n);
size_t x4_encode_heap(const uint8_t *x,size_t n,int arm,int t,size_t cap);
size_t x4_pack(const uint8_t *x,size_t n,uint8_t *y,size_t cap,int arm,int t,size_t budget);
size_t x4_decode_heap(const uint8_t *y,size_t z,size_t n,int t);
int x4_unpack(const uint8_t *y,size_t z,uint8_t *x,size_t n,int t,size_t budget);
#endif
