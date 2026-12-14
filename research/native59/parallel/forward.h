/* SPDX-License-Identifier: Apache-2.0 */
#ifndef NATIVE59_FORWARD_H
#define NATIVE59_FORWARD_H
#include <stdint.h>
#include "par.h"

/* Same non-aliasing buffers and sorted SA contract as kbwt_forward. Reuse
 * an idle, exclusively owned crew. NULL or workers <= 1 selects scalar.
 * No allocation. Discard output on error. No concurrent runs on a crew. */
int n59_forward(kolmo_crew *crew, int workers, const uint8_t *src,
                uint32_t n, const uint32_t *sa, uint8_t *out, uint32_t *primary);
#endif
