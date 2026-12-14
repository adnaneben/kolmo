/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_PHASE4E_KERNELS_H
#define KOLMO_PHASE4E_KERNELS_H
#include <stddef.h>
#include <stdint.h>

/* All pointers may be null for n == 0. No padding or alignment required.
 * Delta uses disjoint ranges. Prefix allows overlapping read-only ranges. */
void e4_delta(const uint8_t *in, uint8_t *out, size_t n);
void e4_restore(uint8_t *data, size_t n);
size_t e4_prefix(const uint8_t *a, const uint8_t *b, size_t n);

/* Bind once per caller if per-match dispatch would be expensive.
 * E4_BEST always succeeds. An unavailable request returns NULL. */
enum e4_kind { E4_BEST, E4_C, E4_NEON, E4_SSE2, E4_AVX2, E4_AVX512BW, E4_COUNT };
struct e4_ops {
    const char *name;
    void (*delta)(const uint8_t *, uint8_t *, size_t);
    void (*restore)(uint8_t *, size_t);
    size_t (*prefix)(const uint8_t *, const uint8_t *, size_t);
};
const struct e4_ops *e4_select(enum e4_kind kind);

#endif
