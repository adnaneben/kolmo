/* CLAUDE 2026-12-17: copied from research/native59/phase4b/transform.h at commit e998066d
 * (Codex, Phase 4B, P4B1) into phase4j, Claude's performance work on P4B1.
 * Unchanged unless a CLAUDE 2026-12-17 comment below says otherwise. */
/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P4B_TRANSFORM_H
#define KOLMO_P4B_TRANSFORM_H
#include <stdint.h>
enum { B4_MAX=128<<20 };
int b4_sa(const uint8_t *, int32_t *, int, int);
int b4_forward(const uint8_t *, uint8_t *, int32_t *, int, int, int32_t *, int);
int b4_inverse(const uint8_t *, uint8_t *, int32_t *, int, int, const int32_t *, int);
#endif
