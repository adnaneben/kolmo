/* Kolmo KRange scalar byte coder. SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_KRANGE_H
#define KOLMO_KRANGE_H
#include <stddef.h>
#include <stdint.h>

/* Disjoint input and output. n is the exact uncompressed size supplied by
 * the caller. Empty input maps to an empty stream. Zero means success.
 * Failure may modify the destination, but *written is zero on failure.
 * The caller supplies integrity checks and framing. */
int krange_encode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, size_t *written);
int krange_decode(const uint8_t *src, size_t len, uint8_t *dst, size_t n);
/* Static byte rANS with the same buffer and return conventions. Accepts
 * n <= UINT32_MAX. The encoder uses the entire destination as scratch.
 * 2*n + 547 is a conservative capacity when representable in size_t.
 * Singleton alphabets rely on caller-supplied n. */
int krans_encode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, size_t *written);
int krans_decode(const uint8_t *src, size_t len, uint8_t *dst, size_t n);
#endif
