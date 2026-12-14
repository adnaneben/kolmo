/* Experimental post-BWT transform. Apache-2.0. */
#ifndef KOLMO_KQLFC_H
#define KOLMO_KQLFC_H
#include <stddef.h>
#include <stdint.h>

/* Disjoint input/output. Zero on success, negative on bad input or capacity.
 * Maximum encoded length n + floor(n/2), checked by the caller for overflow.
 * Pass the exact original length n to decode. Failed output is unspecified.
 * No checksum here. The surrounding frame is responsible for integrity. */
int kqlfc_encode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, size_t *written);
int kqlfc_decode(const uint8_t *src, size_t len, uint8_t *dst, size_t n);
#endif
