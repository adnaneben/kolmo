/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P4F_ROUTE_H
#define KOLMO_P4F_ROUTE_H
#include <stddef.h>
#include <stdint.h>

/* Encoder-only routing. -1 means store raw, 0..5 are P4B1 policies in
 * frame.h order, 6 means the independent context model, if enabled.
 * A NULL pointer or out-of-range length declines without reading bytes.
 * The caller still validates input and handles framing and coding errors. */
int f4_select(const uint8_t *x, size_t n, int allow_model);

enum {
    F4_RAW = -1, F4_MODEL = 6, F4_MAX = 128 << 20, F4_MODEL_MAX = 8 << 20,
    F4_SAMPLE_MAX = 4096, F4_PROBE_MAX = 1024
};
enum f4_reason {
    F4_SHORT, F4_DIFFUSE, F4_TEXT, F4_SMOOTH, F4_SHIFT, F4_FALLBACK
};
/* Strength of the rule's evidence, not a probability or a safety test.
 * sample counts positions in windows, probes counts extra bytes inspected. */
enum f4_confidence { F4_LOW, F4_MEDIUM, F4_HIGH };
struct f4_plan {
    int arm;
    unsigned reason, confidence, sample, probes;
    unsigned live, plain, letters, spaces, punctuation, zeros;
    unsigned energy, recurring, equal, distance, delta_sq, mean_sq, drift;
};
struct f4_plan f4_plan(const uint8_t *x, size_t n, int allow_model);
#endif
