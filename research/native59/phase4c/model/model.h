/* SPDX-License-Identifier: Apache-2.0
 * Kolmo native59 Phase 4C. Private, whole-block M4C1 trial. */
#ifndef KOLMO_P4C_MODEL_H
#define KOLMO_P4C_MODEL_H
#include <stdint.h>
#include <stddef.h>

#define M4_MAX ((size_t)128 << 20)
#define M4_HEADER 16u
/* Out-of-domain n gives a zero bound and SIZE_MAX scratch. Scratch
 * excludes caller I/O and allocator overhead. Non-overlapping I/O only.
 * A failed call may have written within its output buffer. */
size_t m4_bound(size_t n);
size_t m4_encode_heap(size_t n);
size_t m4_decode_heap(size_t n);
/* Return complete bytes or zero on error. Success requires only exact cap. */
size_t m4_pack(const uint8_t *src, size_t n, uint8_t *out, size_t cap);
/* Supply exact raw size from a separately trusted limit. Zero on success. */
int m4_unpack(const uint8_t *src, size_t z, uint8_t *out, size_t n);

enum { M4_RAW, M4_BACKOFF, M4_MIX };
size_t m4_pack_variant(const uint8_t *src, size_t n, uint8_t *out, size_t cap,
                       unsigned variant);
#endif
