/* SPDX-License-Identifier: Apache-2.0
 * Untimed private body. See WIRE.md. No integrity protection. All
 * buffers must be disjoint. Ignore destination contents on failure. */
#ifndef KOLMO_RESEARCH_TC_H
#define KOLMO_RESEARCH_TC_H
#include <stdint.h>
#include <stddef.h>

size_t tc_enc(const uint8_t *x, size_t n, uint8_t *out, size_t cap, int mode);
int tc_dec(const uint8_t *in, size_t z, uint8_t *out, size_t n);
#endif
