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
/* CLAUDE 2026-12-17 (lane C): b4_forward() and b4_inverse() now accept any step >= 1 (was: a power of two;
 * Codex's P4B1 frame keeps passing 4 MiB). New: b4_forward_col(src, a, n, step, rows, threads) leaves the
 * column in the first n bytes of a instead of a separate buffer (sort.c). */
int b4_forward_col(const uint8_t *, int32_t *, int, int, int32_t *, int);
/* CLAUDE 2026-12-18 (lane K): b4_sa(), b4_forward() and b4_forward_col() now sort one block on `threads` threads
 * (sort.c K1; the suffix array, column and rows are the same at any thread count). b4_sort_par_heap(n, threads)
 * is the heap the threaded sort uses beyond the one-thread sort's (0 when threads < 2 or n is too short to be
 * threaded); a caller that bounds its memory (frame.c encode_task()) adds it when it passes threads >= 2. */
#include <stddef.h>
size_t b4_sort_par_heap(int, int);
/* CLAUDE 2026-12-26 (lane BF): b4_forward_col() plus the column's run-head counts per PJM segment, counted by the
 * one-thread last sweep (sort.c); the last argument is set to 1 when they are complete. */
int b4_forward_col_counted(const uint8_t *, int32_t *, int, int, int32_t *, int, uint32_t (*)[256], int, int *);
#endif
