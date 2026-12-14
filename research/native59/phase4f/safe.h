/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P4F_SAFE_H
#define KOLMO_P4F_SAFE_H
#include "route.h"

/* V2 ablation. F4_DIFFUSE now identifies a rejected bypass proposal.
 * This change removes one shortcut. Smaller output is not guaranteed. */
struct f4_plan f4_safe_plan(const uint8_t *x, size_t n, int allow_model);
#endif
