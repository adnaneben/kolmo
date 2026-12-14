/* Kolmo scalar Burrows-Wheeler transform. SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_KBWT_H
#define KOLMO_KBWT_H
#include <stdint.h>
#include <stddef.h>

/* All buffers must be disjoint. The sorted suffix array contains n offsets
 * excluding the sentinel suffix. The implicit sentinel sorts below every byte.
 * primary is the omitted sentinel's row in the full last column (1..n).
 * For n=0 primary is 0 and buffer arguments may be NULL.
 * Returns 0 on success, -1 on error. Discard output on failure. */
int kbwt_forward(const uint8_t *src, uint32_t n, const uint32_t *sa,
                 uint8_t *out, uint32_t *primary);
/* Caller scratch is disjoint from input and output, with no alignment
 * requirement. 4*n bytes (SIZE_MAX if not representable) plus a fixed
 * 256-entry uint32_t histogram on the stack. No heap allocations.
 * Accepts only a single LF cycle visiting all rows. */
size_t kbwt_inverse_bytes(uint32_t n);
int kbwt_inverse_work(const uint8_t *src, uint32_t n, uint32_t primary,
                      uint8_t *out, void *work, size_t bytes);
/* Convenience wrapper allocating the above scratch internally. */
int kbwt_inverse(const uint8_t *src, uint32_t n, uint32_t primary, uint8_t *out);
#endif
