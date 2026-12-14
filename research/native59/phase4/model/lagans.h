/* SPDX-License-Identifier: Apache-2.0 */
#ifndef NATIVE59_P4_LAGANS_H
#define NATIVE59_P4_LAGANS_H
#include <stddef.h>
#include <stdint.h>
/* Experimental payload. No checksum or original length inside this payload.
 * Disjoint buffers, n <= 2^27. Return zero on success. Discard on error.
 * Empty input has a zero-byte encoding. Output capacity 2*n+785 suffices. */
int p4_ans_encode(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written);
int p4_ans_decode(const uint8_t *src,size_t len,uint8_t *dst,size_t n);
/* Fixed prediction with either 1 or 4 rANS states. lagid=0 for identity,
 * 1..14 for modular differences at distances 1 through 8192.
 * Bit 5 enables smoothing, bits 8..15 hold the expected drift. */
int p4_ans_fixed(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,
                 size_t *written,unsigned lagid,unsigned states);
uint8_t p4_prediction(const uint8_t *src,size_t i,unsigned id);
unsigned p4_lag(const uint8_t *src,size_t n);
#endif
