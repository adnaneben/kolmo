/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P4C_TRANSFORM_H
#define KOLMO_P4C_TRANSFORM_H

#include "../../phase4b/transform.h"

/* Same arguments as b4_inverse. For one sample and n <= 4 MiB these
 * routines use n+1 words, no heap, and allow src == out. Discard the
 * output after any error. Other sizes or sample counts delegate to B4. */
int c4_single(const uint8_t *, uint8_t *, int32_t *, int, int, const int32_t *, int);
int c4_inverse(const uint8_t *, uint8_t *, int32_t *, int, int, const int32_t *, int);

/* Optional forward ablation. Link forward.c and the B4 sorter. */
int c4_sa(const uint8_t *, int32_t *, int, int);
int c4_forward(const uint8_t *, uint8_t *, int32_t *, int, int, int32_t *, int);

#endif
