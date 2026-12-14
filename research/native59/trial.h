/* SPDX-License-Identifier: Apache-2.0
 * Isolated, unstable experiment. Never emit as a Kolmo frame.
 * Buffers, workspace and written must be disjoint. The work pointer
 * is 8-byte aligned malloc storage. Discard outputs on error.
 * Caller supplies original size and independently enforces its limit. */
#ifndef N59_TRIAL_H
#define N59_TRIAL_H
#include <stdint.h>
#include <stddef.h>
enum { N59_HEADER = 24, N59_MAX = 128u << 20, N59_ALL = 1023 };
size_t n59_enc_bytes(size_t n);
size_t n59_dec_bytes(size_t n);
/* mask bit i admits pipeline i: 1=LZP, 2=ranks, 4=rANS in i for i<8.
 * Bits 8/9 admit fused ranks/runs without/with KLZP (wire modes 10/11).
 * Stores raw if no smaller candidate, including mask==0. */
int n59_pack(const uint8_t *in, size_t n, uint8_t *out, size_t cap,
             size_t *written, void *work, size_t bytes, unsigned mask);
int n59_unpack(const uint8_t *in, size_t len, uint8_t *out, size_t n,
               void *work, size_t bytes);
#endif
