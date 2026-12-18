/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-18 (lane M): new file, not Codex code. The scratch b4_inverse() (inverse.c) needs.
 *
 * b4_inverse(src, out, a, n, step, rows, threads) uses `a` as scratch. Until lane M it needed 4(n+1) bytes there (one
 * 32-bit link per row). From lane M on, a column longer than INV_COMPACT_MIN bytes is inverted with COMPACT links
 * (inverse.c, "Compact links"): INV_W = INV_K + 8 bits per row plus a table of 256 32-bit bases per block of 2^INV_K
 * rows, about 2.8n bytes instead of 4n. (CLAUDE 2026-12-18 (lane R4): measured b4_inverse_scratch() = 3.016n for
 * n of 32 MiB + 1 to 64 MiB, e.g. 202,376,206 bytes = 193 MiB for 64 MiB, matching lane M's "193 instead of 256 MiB";
 * the 2.8n above is too low. Comment only.) b4_inverse_scratch(n) is the exact number of bytes b4_inverse() uses in `a`
 * for a column of n bytes, whatever the thread count; it is never more than 4(n+1), so a caller that still allocates
 * 4(n+1) bytes stays correct (only the frame's decoder, frame.c, allocates less; probes-m/frame-m.patch).
 *
 * The bytes written to `out` do not depend on the mode, the thread count or the CPU: the mode is chosen by n alone,
 * and every mode computes the same LF mapping with integer arithmetic. */
#ifndef KOLMO_P4J_INVERSE_H
#define KOLMO_P4J_INVERSE_H
#include <stddef.h>
/* Columns longer than this use compact links. 32 MiB: blocks of at most 32 MiB keep the 32-bit links (the target
 * was: no cost on them); P4J_TEST_SCALE builds lower it so that the tests reach the compact path with small inputs. */
#ifndef INV_COMPACT_MIN
#ifdef P4J_TEST_SCALE
#define INV_COMPACT_MIN (1<<12)
#else
#define INV_COMPACT_MIN (1<<25)
#endif
#endif
size_t b4_inverse_scratch(int n);
/* b4_inverse_heap(n, threads): the heap b4_inverse() allocates itself (malloc) beyond the scratch, at most: the
 * ruling-set walk's pool and tables (inverse.c, "The walk on several threads"), 0 with one thread or n < RULE_MIN.
 * About 1.2 MiB for n = 64 MiB at four threads. If that malloc fails, b4_inverse() walks the chains instead. */
size_t b4_inverse_heap(int n, int threads);
#endif
