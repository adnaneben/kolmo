/* Kolmo native suffix ordering. Apache-2.0. */
#ifndef KOLMO_KSA_H
#define KOLMO_KSA_H

#include <stdint.h>
#include <stddef.h>

/* Order n byte suffixes lexicographically, shortest first on prefix ties.
 * The implicit end marker precedes every byte and has no output entry.
 * src and sa (n uint32_t offsets) must not overlap. For n == 0 both may
 * be NULL. Returns 0 on success, -1 on invalid input or allocation failure.
 * Scratch for n > 1 is 12*n bytes plus a fixed 256-counter histogram. */
int ksa_build(const uint8_t *src, uint32_t n, uint32_t *sa);

/* Induced ordering (SA-IS) with the same implicit end marker. No allocation.
 * Query excludes the n-word output and stack. SIZE_MAX means unsupported
 * (n > INT32_MAX or unaddressable output). For n >= 2 the result is
 * 4*max(256,floor(n/4)) + ceil(n/8) bytes. At most 31 scalar stack levels.
 * Use disjoint buffers and an 8-byte aligned malloc workspace (NULL for n < 2).
 * Returns -1 before writing on invalid size, missing or unaligned storage. */
size_t ksa_induced_bytes(uint32_t n);
int ksa_induced(const uint8_t *src, uint32_t n, uint32_t *sa,
                void *work, size_t bytes);

#endif
