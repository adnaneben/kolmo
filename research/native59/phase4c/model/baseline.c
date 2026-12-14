/* SPDX-License-Identifier: Apache-2.0
 * Test comparator only. Built as a separate shared object. */
#include "vectors_common.h"

int reference_write(const uint8_t *x, int n, uint8_t *wire, size_t cap) {
    return indep_reference.c18_compress(x, wire, cap, n, &VEC_C18[0], 1);
}

int reference_read(const uint8_t *wire, size_t z, uint8_t *x, int n) {
    return indep_reference.c18_decompress(wire, z, x, n, 1);
}
