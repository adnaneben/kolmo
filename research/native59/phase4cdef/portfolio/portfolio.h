/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P4X_PORTFOLIO_H
#define KOLMO_P4X_PORTFOLIO_H
#include "exchange.h"

/* Opt-in size trial. Disjoint buffers. Scratch is independent of cap.
 * Standard x4_bound, x4_decode_heap and x4_unpack apply to the result. */
size_t x4_portfolio_encode_heap(const uint8_t *x, size_t n, int threads);
size_t x4_portfolio_pack(const uint8_t *x, size_t n, uint8_t *out, size_t cap,
                         int threads, size_t budget);
#endif
