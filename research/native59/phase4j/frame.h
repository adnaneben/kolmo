/* CLAUDE 2026-12-17: copied from research/native59/phase4b/frame.h at commit e998066d
 * (Codex, Phase 4B, P4B1) into phase4j, Claude's performance work on P4B1.
 * Unchanged unless a CLAUDE 2026-12-17 comment below says otherwise. */
/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P4B_FRAME_H
#define KOLMO_P4B_FRAME_H
#include "transform.h"
#include <stddef.h>
/* CLAUDE 2026-12-17 (lane B): new policy B4_TRIAL = 6. 4 MiB blocks like B4_PREDICT, but each block's mode is
 * chosen by coding a sample of the block in the candidate modes (frame.c, trial()), not by choose()'s guess.
 * It writes ordinary P4B1 frames (same header, entries and modes), so Codex's phase4b decoder reads them.
 * Policies 0-5 are unchanged and give the same bytes as phase4b. */
/* CLAUDE 2026-12-17 (lane C): new policy B4_P4J = 7, the only one that writes the new P4J1 frame (FORMAT.md):
 * one block when the input is at most 32 MiB, otherwise equal blocks of at most 32 MiB; 32-bit entry fields
 * (P4B1's were 24-bit); R = 1, 8 or 16 sampled rows per column block, decoded with R interleaved chains; the
 * block mode is chosen exactly as under B4_TRIAL (lane B's trial, unchanged). b4_unpack() reads both P4B1 and
 * P4J1 frames, telling them apart by the magic. Policies 0-6 still write P4B1 with the same bytes. */
/* CLAUDE 2026-12-17 (lane E): five new policies, 8 to 12, that write version 2 of the P4J frame ("P4J2",
 * FORMAT.md): the same blocks, modes and rows as B4_P4J, but the BWT column of COLUMN, DIFFERENCE and
 * COPIED_COLUMN blocks is coded by lane D's model PJM (model/pjm.c) with the preset the policy names, and the
 * entry's former reserved byte records the column coder (0 run coder, 1 PJM lite, 2 mix, 3 fast, 4 strong).
 * B4_PJM_AUTO picks the preset per block as lane D's PJM_AUTO does (strong; mix when the column has more than
 * 0.7 runs per byte) and records the preset it used. Policies 0-7 are unchanged (B4_P4J still writes version 1,
 * byte for byte as lane C); the decoder reads P4B1 and both P4J versions. */
enum { B4_SMALL, B4_LARGE, B4_AUTO, B4_COPY, B4_PREDICT, B4_MEAN, B4_TRIAL, B4_P4J,
       B4_PJM_LITE, B4_PJM_MIX, B4_PJM_FAST, B4_PJM_STRONG, B4_PJM_AUTO };
enum { RAW, COLUMN, DIRECT_RUN, STATIC, DIFFERENCE, COPIED, COPIED_COLUMN, DELTA, MEAN };
/* CLAUDE 2026-12-17 (lane C): b4_bound(n) is now the larger of the P4B1 and the P4J1 bounds (P4J1 entries
 * carry up to 16 rows). b4_encode_heap(..., B4_P4J, ...) assumes cap >= b4_bound(n): the blocks are then coded
 * in place in the caller's output buffer; with a smaller cap b4_pack_limited() needs n more bytes (an n-byte
 * staging buffer, as every P4B1 policy uses) and checks the budget for that.
 * Disjoint raw and encoded buffers. Caller supplies a trusted length.
 * Discard output on error. This is an isolated research format only. */
size_t b4_bound(size_t n);
/* Explicit live heap bytes excluding caller buffers, stack, thread runtime
 * and allocator overhead. SIZE_MAX signals invalid query arguments. */
size_t b4_encode_heap(const uint8_t *src,size_t n,int policy,int threads);
size_t b4_decode_heap(const uint8_t *src,size_t z,size_t n,int threads);
size_t b4_pack_limited(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads,size_t budget);
int b4_unpack_limited(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads,size_t budget);
size_t b4_pack(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads);
int b4_unpack(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads);
/* CLAUDE 2026-12-24 (lane U): b4_unpack_ex(): b4_unpack_limited() plus the input release. With release == NULL it is
 * b4_unpack_limited(). With a callback, release(ctx) is called at most once: for a frame that passes validation and
 * the budget, after every block's phase 1 (the column decode; P4B1: after the whole decode) and before the scratch
 * of phase 2 (the inverses) is allocated; from then on the decoder never reads src, so the caller may free or unmap
 * the frame's bytes there (and must free them itself when release() was not called). The output bytes and the return
 * value are those of b4_unpack_limited(); b4_decode_heap() bounds its heap too (it excludes src and out, as before).
 * [CLAUDE 2026-12-25 (lane R6FIX): stale since lane D1 (frame.c j_links_pass()): at one thread, when a P4J frame has
 * blocks whose links the model decoder writes (fused), release(ctx) comes right after the LAST fused block's phase 1:
 * after the phase 1 of every other block and after phase 2 of the fused blocks before it, and the scratch of phase 2
 * is allocated before it. What holds in every case: release() is called at most once, only for a frame that passed
 * validation and the budget, and the decoder never reads src after it.] */
int b4_unpack_ex(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads,size_t budget,
                 void (*release)(void *),void *ctx);
/* CLAUDE 2026-12-27 (lane SC): the frame's CRC pass shared with the caller's own CRC (frame.c, sc_word()). Both take
 * *crc = the CRC-32C (Castagnoli, kolmo_crc32c()'s value) of the bytes the caller has handled before this call, 0 to
 * start, and on success replace it with the CRC-32C of those bytes followed by the n input bytes (b4_pack_crc(),
 * success: a frame was written, z > 0) or the n output bytes (b4_unpack_crc(), success: 0); on failure *crc is
 * unchanged. The frame, the output, the return values and the release() call are b4_pack()'s and b4_unpack_ex()'s.
 * From 64 KiB on the value comes from the pass that computes (or checks) the frame's own CRC word, so the caller
 * need not read the bytes a second time (kwrap_p4j.h's container CRC). */
size_t b4_pack_crc(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads,uint32_t *crc);
int b4_unpack_crc(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads,size_t budget,
                  void (*release)(void *),void *ctx,uint32_t *crc);
/* CLAUDE 2026-12-17 (lane F): P4J frames whose run-coded streams hold a run of 2^23-1 bytes or more are written
 * as version 3 (P4J1 layout, policy B4_P4J) or 4 (P4J2 layout, policies 8-12) with the run coder's long-run
 * escape (FORMAT.md, "Long runs"); every other frame keeps version 1 or 2 and its bytes. The decoder reads all
 * four versions. Two switches for tests only: -DP4J_SELFCHECK (b4_pack_limited() decodes every frame it writes
 * and aborts on a mismatch, frame.c) and -DP4J_TEST_HOOKS (the variable below forces the mode of every block of
 * a P4J frame instead of the trial; longrun_test.c). Neither is used by the bench binaries. */
#ifdef P4J_TEST_HOOKS
typedef struct { int on; unsigned method,lag; int prefilter; } P4jTestForce;
extern P4jTestForce p4j_test_force;
#endif
#endif
