/* Kolmo native prediction prototype. Apache-2.0. */
#ifndef KOLMO_KLZP_H
#define KOLMO_KLZP_H
#include <stddef.h>
#include <stdint.h>

/* Separate input and output buffers. Return zero on success, -1 otherwise.
 * Encode needs at most n + ceil(n/8) bytes. Decode requires exact lengths.
 * No checksum is included. The caller handles integrity and size limits. */
int klzp_encode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap, size_t *written);
int klzp_decode(const uint8_t *src, size_t len, uint8_t *dst, size_t n);

/* Caller-owned, disjoint, 8-byte aligned scratch for the uncompressed
 * length n. Pass NULL when klzp_bytes(n) is zero. Work variants allocate
 * nothing. On encode failure *written is zero. Discard partial output. */
size_t klzp_bytes(size_t n);
int klzp_encode_work(const uint8_t *src, size_t n, uint8_t *dst, size_t cap,
                     size_t *written, void *work, size_t bytes);
int klzp_decode_work(const uint8_t *src, size_t len, uint8_t *dst, size_t n,
                     void *work, size_t bytes);
#endif
