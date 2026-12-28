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
#include <stdint.h> /* CLAUDE 2026-12-24 (lane D1): b4_inverse_links() */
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
 * About 1.2 MiB for n = 64 MiB at four threads. If that malloc fails, b4_inverse() walks the chains instead.
 * CLAUDE 2026-12-23 (lane SF): the contract above is stale since lane S; it is now: the most heap b4_inverse()
 * allocates itself for a column of n bytes when it is called with `threads` threads (any row count up to 64, any
 * input, valid or not): with two or more threads (after b4_inverse()'s own clamp) the ruling-set walk's pool and
 * tables, 0 when n < RULE_MIN (1 MiB); with one thread the multi-start walk's (inverse.c mask_walk(), lane S), 0
 * when n < MW_MIN (2 MiB). One thread (mw_size() since lane SF, computed): 0.71 MiB at 2 MiB, 0.72 at 8 MiB, 0.85
 * just below 16 MiB, 0.73 at 16 MiB, 0.87 at 32 MiB, 1.15 at 64 MiB, 1.71 at 128 MiB (lane S: 1.69 to 2.97 MiB); two
 * threads 0.54 to 1.64 MiB, four 1.05 to 2.15 MiB. It bounds that thread count only, and neither count's figure is
 * always the larger, so a caller that may run an inverse with different thread counts takes the largest of them
 * (frame.c j_decode_bound(): the frame's count and the block's share). If that malloc fails, b4_inverse() walks the
 * chains instead (same bytes). */
size_t b4_inverse_heap(int n, int threads);
/* CLAUDE 2026-12-24 (lane D1): THE INVERSE FROM LINKS THE MODEL DECODER WROTE (model/pjm.h pjm_dec_links()).
 * b4_inverse_chk_bytes(n): where the packed entries start in the scratch of a column of n > INV_COMPACT_MIN bytes
 * (the compact layout: chk, then the entries; 0 for the plain layout of n <= INV_COMPACT_MIN, whose 32-bit entries
 * start at the scratch's first byte). b4_inverse_links(out, a, n, step, rows, threads, cnt): b4_inverse() without its
 * build passes: `a` (b4_inverse_scratch(n) bytes) holds the entries pjm_dec_links() wrote for the primary row rows[0]
 * (plain: occ << 8 | c per row; compact: chk counts and the 24-bit entries), cnt the byte counts; the result, the
 * return value and the checks are b4_inverse()'s on the column those entries describe. In the plain layout a column
 * in which a byte occurs more than 2^24 times (b4_inverse()'s wide mode, whose links hold ranks of up to 31 bits) is
 * first written out to `out` from the entries' bytes and inverted by b4_inverse() in place. */
size_t b4_inverse_chk_bytes(int n);
int b4_inverse_links(uint8_t *out, int32_t *a, int n, int step, const int32_t *rows, int threads,
                     const uint32_t cnt[256]);
#endif
