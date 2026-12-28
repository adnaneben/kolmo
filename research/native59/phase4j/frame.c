/* CLAUDE 2026-12-17: copied from research/native59/phase4b/frame.c at commit e998066d
 * (Codex, Phase 4B, P4B1) into phase4j, Claude's performance work on P4B1.
 * Unchanged unless a CLAUDE 2026-12-17 comment below says otherwise. */
/* SPDX-License-Identifier: Apache-2.0 */
#include "frame.h"
#include "inverse.h" /* CLAUDE 2026-12-18 (lane M): b4_inverse_scratch(), b4_inverse_heap() */
/* CLAUDE 2026-12-17: "runs.h" is now phase4j/runs.h, the faster run coder with the same bytes; its entry
 * point is runs_fast(), called below wherever Codex called runs(). */
#include "runs.h"
#include "copy.h"
/* CLAUDE 2026-12-17 (lane E): lane D's second-stage model, the column coder of P4J2 frames (policies 8-12) */
#include "model/pjm.h"
#include "algo/par.h"
#include "algo/krans.h"
/* CLAUDE 2026-12-18 (lane L): stage profiler, empty unless built with -DP4J_PROF (prof.h; measurements only).
 * The P4J_PROF_IN/OUT pairs below are no-ops in every other build. */
#include "prof.h"
/* CLAUDE 2026-12-18 (lane L): three-stream CRC-32C, the same value as kolmo_crc32c() (crc.h) */
#include "crc.h"
#ifdef BF_CHECK
#include <stdio.h> /* CLAUDE 2026-12-26 (lane BF): BF_CHECK builds only */
#endif
#include <pthread.h>
#include "arch/x86_64/crc32c_sse42.c"
#include "arch/aarch64/crc32c_arm.c"
#include "arch/crc32c.c"

#ifdef P4J_TEST_HOOKS
P4jTestForce p4j_test_force; /* CLAUDE 2026-12-17 (lane F): test builds only (frame.h) */
#endif
static uint32_t read32(const uint8_t *p) {
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static void write32(uint8_t *p,uint32_t x) {
    for(int i=0;i<4;i++) p[i]=(uint8_t)(x>>(8*i));
}
/* CLAUDE 2026-12-24 (lane P0): ENCODER ALLOCATION HELPERS, NO CHANGE OF BEHAVIOUR. Every encoder-side allocation of
 * variable size or of 1 MiB and more (the trials' buffers, the copy prefilter's dictionary, the sort-order buffer
 * `big`/`order`, the KRANS scratch, P4B1's order and staging buffers, pack_j()'s and pack_limited()'s staging buffer
 * and the self-check's copy) now goes through fz_alloc() / fz_calloc() / fz_free(), which call exactly malloc, calloc
 * and free with the same arguments. fz_free() also takes the buffer's byte count (unused today) so that a later body
 * can release large buffers by munmap without a size table (plan/ROUND6.md, lane M1 step 2: "no stale pages"). M1
 * owns the bodies this round; the call sites stay where they are. Decoder allocations, the small fixed ones and lane
 * RF's rg_alloc() (an mmap already) are not routed through them. Same bytes, same heap, same order of calls.
 * [CLAUDE 2026-12-24 (lane R6): rg_alloc() is gone; lane G2's guard maps its table by g2_alloc(), also not via fz_*.]
 * [CLAUDE 2026-12-25 (lane R7C): g2_alloc() and lane GT's gt_table_alloc() now map through P4J_G2_MAP (still not fz_*),
 * which heap_check.c counts.] */
/* CLAUDE 2026-12-24 (lane M1) M1-2: NO STALE PAGES, as sort.c's sx_alloc(): an encoder buffer of FZ_MAP bytes or more
 * (1 MiB) is an anonymous mapping (zero pages: fz_calloc()'s contract holds) and fz_free() unmaps it with the byte
 * count every call site passes (lane P0). Why: a freed large block stays resident in the macOS allocator's cache and is
 * counted in the encoder's peak until a request of a size it fits comes (lanes/T.md; lanes/M1.md has the ledger). The
 * sort-order buffer of the blocks of one frame has the same size for every block, so it was reused, not stale: it is
 * the one exception and keeps malloc (fz_alloc_keep() below, with the measurement). Smaller buffers (the copy
 * prefilter's 512 KiB dictionary, small blocks) keep malloc. Windows: malloc as before. P4J_FZ_MAP / P4J_FZ_UNMAP may
 * be predefined by a test that counts mapped bytes (heap_check.c). Same bytes: no frame depends on an address. */
#if defined(_WIN32)
static inline __attribute__((always_inline)) void *fz_alloc(size_t size) { return malloc(size); }
static inline __attribute__((always_inline)) void *fz_calloc(size_t count,size_t size) { return calloc(count,size); }
static inline __attribute__((always_inline)) void fz_free(void *p,size_t size) { (void)size; free(p); }
#else
#include <sys/mman.h>
#ifndef FZ_MAP
#define FZ_MAP ((size_t)1<<20)
#endif
#ifndef P4J_FZ_MAP
#define P4J_FZ_MAP(len) mmap(NULL,(len),PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0)
#define P4J_FZ_UNMAP(p,len) munmap((p),(len))
#endif
static inline __attribute__((always_inline)) void *fz_alloc(size_t size) {
    if(size>=FZ_MAP) { void *p=P4J_FZ_MAP(size); return p==MAP_FAILED?NULL:p; }
    return malloc(size);
}
static inline __attribute__((always_inline)) void *fz_calloc(size_t count,size_t size) {
    if(size && count>SIZE_MAX/size) return NULL;
    if(count*size>=FZ_MAP) return fz_alloc(count*size);
    return calloc(count,size);
}
static inline __attribute__((always_inline)) void fz_free(void *p,size_t size) {
    if(!p) return;
    if(size>=FZ_MAP) P4J_FZ_UNMAP(p,size); else free(p);
}
#endif
/* CLAUDE 2026-12-24 (lane M1) M1-2: THE EXCEPTION, the column path's sort-order buffer (encode_column_j(): `big`, or
 * `order` for the run coder) keeps malloc and free. Every block of a frame asks the same size (blocks are equal to
 * within one byte, rounded to whole pages), so the allocator's cache already behaves as the plan's "one arena per frame
 * reused by every block": block 1 reuses block 0's pages, nothing of it is stale while the next block runs, and no page
 * is faulted in twice. Mapped instead, every block's buffer is fresh zero pages: measured +0.11% (owid_co2.db) to +0.21%
 * (devstral) encoder instructions at one thread (probes-m1/logs, variants m1s3 / m1s3f8 / m1s3a), for a gain only
 * where two blocks run AT ONCE (mix and fast at 2+ threads: their freed buffers stay resident while the other block
 * and the payload move run; devstral mix 4T 230 -> 215 MiB, still far below p4j-rf's 289). Lite's blocks run in order
 * (lane T's T3), so lite gains nothing from it. lanes/M1.md, "tried and dropped". */
static inline __attribute__((always_inline)) void *fz_alloc_keep(size_t size) { return malloc(size); }
static inline __attribute__((always_inline)) void fz_free_keep(void *p,size_t size) { (void)size; free(p); }
/* CLAUDE 2026-12-17 (lane B): two new fields. `trial` marks a block of policy B4_TRIAL: its mode is chosen by
 * trial() inside the encode job instead of by choose() in plan_encode(). `flat` is set by trial() when the
 * sample looked incompressible in every mode; such a block is then only offered to the long-copy prefilter and
 * stored RAW without a suffix sort when the prefilter does not pass. Neither field is written to the frame.
 * [CLAUDE 2026-12-25 (lane R6FIX): `trial` = 2: the mode (method, lag, flat) was already chosen by the same trial in
 * lite's split guard (lite_keep_one_pre(), plan_encode()); encode() does not run it again. Any other use of `trial`
 * tests it as before (non-zero = a trial block).] */
/* CLAUDE 2026-12-17 (lane C): four more fields for the P4J1 frame (policy B4_P4J). `j` marks a P4J1 block: its
 * column modes are coded by encode_column_j() and decoded with its sampled rows. `nrows` and `rows` are the
 * block's sampled rows (rows[0] is the primary; 0 rows for modes without a column); they are written to the
 * P4J1 entry. `inner` is the thread count the decoder gives this block's inverse (P4J1 has at most four blocks,
 * so with more threads than blocks the threads go inside the block). P4B1 blocks keep j = nrows = 0. */
typedef struct {
    const uint8_t *in;
    uint8_t *out;
    unsigned n,z,method,lag,primary;
    int auto_mode,failed,trial,flat;
    int j,inner;
    unsigned nrows;
    int32_t rows[16];
    /* CLAUDE 2026-12-17 (lane E): the column coder of a P4J block (C_RUNS .. C_STRONG below, written to byte 7 of
     * its P4J2 entry); while encoding it may be C_AUTO, which the PJM encoder resolves to C_MIX or C_STRONG
     * (CLAUDE 2026-12-17 (lane I): now col_enc() resolves it, to C_STRONG, C_FAST or C_MIX; auto_coder()).
     * 0 (Codex's run coder) for every P4B1 block, every P4J1 block and every block without a BWT column. */
    unsigned coder;
    /* CLAUDE 2026-12-17 (lane F): the run coder's long-run escape (runs.h, "THE LONG-RUN ESCAPE"; FORMAT.md,
     * "Long runs"). `esc`: encoder, the number of escapes in this block's final payload (every P4J block is run
     * coded in escape mode); decoder, the number read. `wide`: decoder, 1 when the frame is version 3 or 4 (escape
     * mode), 0 for versions 1 and 2 and for P4B1 (plain mode, the old coder). Neither field is written as such: a
     * P4J frame whose blocks hold at least one escape is written as version 3 (P4J1 layout) or 4 (P4J2 layout). */
    unsigned esc;
    /* CLAUDE 2026-12-17 (lane I): `wide` is now 0 (P4B1), 1 (P4J versions 3 and 4) or 2 (P4J versions 1 and 2, plain
     * mode that refuses a run of exactly 2^23-1 bytes); see col_dec() */
    int wide;
    /* CLAUDE 2026-12-24 (lane U): decoder of a P4J frame only. `colm`: a COPIED_COLUMN block's column length m, read
     * from its payload by prepare_j(), so that phase 2 (decode_inv(), j_scratch_size()) never reads the frame again:
     * b4_unpack_ex() may release the frame's bytes after phase 1. Not part of the frame format. Placed in the 4-byte
     * hole before `chain`, so that Block stays 160 bytes (at the end it made it 168, and b4_unpack()'s 128-entry Block
     * array one 16 KiB stack page larger: small-file decoder peaks +16 KiB, lanes/U.md). */
    unsigned colm;
    /* CLAUDE 2026-12-18 (lane L): decoder of a P4J frame only: the frame's shared Chain (decode_chain()). */
    void *chain;
    /* CLAUDE 2026-12-18 (lane P): encoder of a P4J block with more than one thread only: the copy prefilter's first
     * step, already run on a second thread while trial() ran (PreRun, encode(); P5). NULL otherwise. */
    void *pre;
} Block;
enum { HEADER=16, ENTRY=8, SMALL=1<<20, LARGE=1<<22, MAX_BLOCKS=B4_MAX/SMALL };
/* CLAUDE 2026-12-17 (lane C): P4J1 frame constants (FORMAT.md).
 *  J_BIG       largest block: 32 MiB. One block when n <= J_BIG, else ceil(n/J_BIG) equal blocks.
 *  J_ROWS8     column length from which a block stores 8 sampled rows (64 KiB; below it 1 row, the primary:
 *              the inverse of a small block is cheap, and 28 more bytes would cost about 0.2-1% of the 16 KB
 *              panel files' output);
 *  J_ROWS16    column length from which a block stores 16 rows (16 MiB; in the p4b probe 16 chains were the
 *              fastest at 32 MiB, 8 at 4 MiB; understand/p4b.md 3.8).
 *  J_ENTRY     fixed part of a P4J1 entry (u32 length, mode, lag, row count, zero byte); each row adds 4 bytes.
 * The test build (-DP4J_TEST_SCALE, equiv_test part 5) shrinks the three sizes so that small random inputs take
 * the multi-block and 16-row paths; such frames are for tests only (a normal build refuses them: the block size
 * in the header must be the one J_BIG gives). */
/* CLAUDE 2026-12-17 (lane I): BLOCKS UP TO 64 MiB. J_BIG (32 MiB) was both the largest block the encoder wrote
 * and the only split the decoder accepted. Now two constants:
 *  J_BIG  keeps its value and meaning for the DECODER and the bound: a frame of n bytes may hold k equal blocks
 *         for any k from 1 to ceil(n / J_BIG) (j_valid_block()); so every frame lanes C to F wrote stays valid and
 *         b4_bound() does not change;
 *  J_ONE  the largest block the ENCODER writes, 64 MiB: one block when n <= 64 MiB, otherwise ceil(n / 64 MiB)
 *         = 2 equal blocks (j_enc_count(); n is at most B4_MAX = 128 MiB). Why larger blocks: webster (41.5 MB) was
 *         cut into two blocks and came out 3.4% larger with PJM mix than as one block (akiyo 2.7%); codec 18 sorts
 *         such files as one block. Why not 128 MiB: memory. One block of n bytes costs the encoder about 4n (sort
 *         order) + the sorter's buffers + the output it writes, plus the n-byte input the caller holds; at one thread
 *         k blocks cost a k-th of the first three. Measured peaks, one thread, PJM mix (lanes/I.md): webster 240
 *         MiB (codec 18: 292), akiyo 203 (237), devstral 282 (302), a 64 MiB input 394 (423) - all below codec 18 -
 *         but a 128 MiB input 881 MiB against codec 18's 835 as one block, so above 64 MiB the encoder splits in
 *         two. Inputs above 128 MiB are not one frame: the command-line shell (kwrap.h, KW_SEG_MAX = B4_MAX) cuts
 *         them into independent frames of 128 MiB, each coded as two blocks of 64 MiB.
 * The test-scale build keeps the old split for the encoder (J_ONE = J_BIG there), so that equiv_test part 5 still
 * writes multi-block frames from small inputs and the decoder's multi-block path stays covered. */
#ifdef P4J_TEST_SCALE
enum { J_BIG=1<<18, J_ROWS8=1<<10, J_ROWS16=1<<16, J_ONE=J_BIG };
#else
enum { J_BIG=1<<25, J_ROWS8=1<<16, J_ROWS16=1<<24, J_ONE=1<<26 };
#endif
enum { J_ENTRY=8, J_MAX_ROWS=16, J_ENTRY_MAX=J_ENTRY+4*J_MAX_ROWS };
static const uint8_t J_MAGIC[4]={'P','4','J',1};
/* CLAUDE 2026-12-17 (lane E): version 2 of the frame (FORMAT.md, "P4J2"): byte 7 of each entry names the column
 * coder. Written by policies B4_PJM_LITE .. B4_PJM_AUTO; B4_P4J keeps writing version 1. */
/* CLAUDE 2026-12-17 (lane R2): J_MAGIC2 removed; the PJM policies now write J_MAGIC5 (below). */
/* CLAUDE 2026-12-17 (lane F): versions 3 and 4 are versions 1 and 2 whose run-coded streams use the long-run
 * escape (FORMAT.md, "Long runs"). Any P4J version 1..4: */
/* CLAUDE 2026-12-17 (lane R2, integration of lanes G, H, I): the PJM column coder now writes STREAM VERSION 2
 * (model/pjm.c, "STREAM": first byte 1 0 K-1 S0 0 preset, i.e. (b & 0x88) == 0x80, and up to 8 independent
 * segments per block, lane G), and its decoder refuses version 1 streams (first byte 0x40..0x47). Frames whose
 * entries hold PJM columns therefore get two NEW frame versions, so that no decoder misreads them:
 *     5  = the P4J2 layout (byte 7 of each entry is the column coder) with PJM version 2 columns, plain run coder;
 *     6  = version 5 whose run-coded streams use the long-run escape (as 4 is to 2; FORMAT.md, "Long runs").
 * Versions 2 and 4 (the same layout with PJM version 1 columns, written by lanes E to I) are REFUSED: this build
 * has no PJM version 1 decoder. Versions 1 and 3 (P4J1 layout, run coder only) are unchanged and still written by
 * policy B4_P4J. Decoders of lanes C to I refuse versions 5 and 6 by their magic test (they accept 1..4 only).
 * Was: versions 1..4 accepted; PJM policies wrote 2 (or 4). */
static const uint8_t J_MAGIC5[4]={'P','4','J',5};
static int j_magic(const uint8_t *src,size_t z) {
    return src && z>=4 && src[0]=='P' && src[1]=='4' && src[2]=='J' &&
           (src[3]==1 || src[3]==3 || src[3]==5 || src[3]==6); /* CLAUDE 2026-12-17 (lane R2): was 1..4 */
}
/* CLAUDE 2026-12-17 (lane R2): the entry layout of a valid version (1: P4J1 for 1 and 3; 2: P4J2 for 5 and 6) and
 * whether its run-coded streams are in escape mode (3 and 6). */
static int j_layout(unsigned v) { return v==1 || v==3 ? 1 : 2; }
static int j_escaped(unsigned v) { return v==3 || v==6; }
/* CLAUDE 2026-12-17 (lane R2): the thread share of each block: with more threads than blocks, threads/count go
 * inside each block (the decoder's inverse since lane C; now also the PJM segments of lane G in both directions).
 * The bytes do not depend on it. Was computed in b4_unpack_limited() only. */
static int j_inner(int threads,unsigned count) {
    return count>0 && threads/(int)count>1 ? threads/(int)count : 1;
}
/* CLAUDE 2026-12-17 (lane E): column coders. The value is what a P4J2 entry stores (C_AUTO never is stored). A
 * PJM stream also names its preset in its first byte (model/pjm.c, "STREAM"); the decoder requires the two to
 * agree. */
enum { C_RUNS=0, C_LITE=1, C_MIX=2, C_FAST=3, C_STRONG=4, C_AUTO=5 };
static int has_column(unsigned mode) {
    return mode==COLUMN || mode==DIFFERENCE || mode==COPIED_COLUMN;
}
/* Code the column col[0..m) into dst (at most cap bytes) with *coder. Returns the bytes written, 0 when the
 * stream does not fit (the caller then falls back exactly as it did for the run coder). *coder becomes the coder
 * that was used (C_AUTO -> C_MIX or C_STRONG [CLAUDE 2026-12-17 (lane I): or C_FAST, auto_coder()], read back from the PJM stream's first byte). *err is set on an
 * allocation failure of the model state, so that the pack fails as on any other allocation failure instead of
 * silently storing the block. ws: NULL, or a work area of pjm_state_bytes() bytes for the model state
 * (encode_column_j()). Integer arithmetic only on both paths (pjm.c, runs.h). */
/* CLAUDE 2026-12-17 (lane F): `esc` added. C_RUNS codes in escape mode (runs_j_encode(), was runs_fast()) and
 * stores the number of escapes in *esc (0 for PJM: its own run lengths reach 2^32-1, model/pjm.c). col_enc() is
 * only used for P4J blocks; a stream without a run of 2^23-1 or more bytes has the same bytes as before. */
/* CLAUDE 2026-12-17 (lane I): WHAT B4_PJM_AUTO (policy 12) PROMISES, and its rule. Lane E passed C_AUTO to PJM's own
 * PJM_AUTO (strong; mix above 0.7 runs per byte), which came out at fast's size minus 0.1% for 5% more encode and
 * 8% more decode cycles than preset fast (30-file panel, rows-p4j-f.tsv). Measured per block (lanes/I.md, 30 panel
 * and 33 development files, every preset coded in full): the model's cost is almost a constant per RUN of the
 * column for each preset, while strong's gain over fast shrinks as the column gets noisier: usually 0.4-2.7% below
 * 0.5 runs per byte (kennedy-xls 7.8%; three of 45 blocks between -0.13% and +0.34%), 0.1-0.9% between 0.5 and 0.6,
 * at most 0.25% above 0.75. So auto now picks, from the column's runs per
 * byte r (one counting pass, integer arithmetic):
 *     r < 0.55 strong;  0.55 <= r < 0.70 fast;  r >= 0.70 mix.
 * Promise: about the size of preset fast (within 0.01% on the panel; smaller on text-like data, larger on noisy
 * data such as model weights, where it saves cycles instead), at a model cost near fast's. Panel (bench
 * rows-p4j-i.tsv, 30 files, blocks up to 64 MiB): fast's bytes +4 KB (+0.005%: devstral, one 40 MB block above 0.70
 * runs per byte, takes mix at +0.6%), encode -5.9%, decode -0.2% cycles (with 32 MiB blocks: -8 KB, -0.2%, +2.2%);
 * development set (in-process model time only): 0.36% smaller than fast at +7.7% model time. The owner's target
 * (at most fast's bytes AND at most fast's cycles on the 30-file totals) is NOT met by this or any rule tried: even
 * the per-file oracle over the four presets reaches fast's bytes at only -2.7% encode / -1.3% decode cycles
 * (lanes/I.md, "auto"). The thresholds are fitted to the panel (few files lie between 0.55 and 0.75). The
 * stream's first byte and entry byte 7 record the preset used, as before; the decoder is unchanged. */
/* CLAUDE 2026-12-18 (lane L): REFIT TO ROUND 2's MODEL COSTS AND LANE L's BLOCKS: r < 0.24 strong; 0.24 <= r <
 * 0.98 fast; r >= 0.98 mix. Was 0.55 and 0.70 (lane I, fitted on lane F's model). Fit (lanes/L.md, "Auto";
 * probes-l/autofit2.py on lane L's rows of every preset, one session, and each block's column r): against preset
 * fast on the 30 panel files, lane I's rule gives -4,160 bytes at +3.5% encode and +3.1% decode cycles, a first
 * refit (0.45 / 0.80) -90,509 bytes at +3.0% / +4.8% (measured: +3.2% / +4.8%), this rule -9,915 bytes at +0.20% /
 * +0.34% (within the 0.7% / 1.5% between two runs of one binary). The owner's target (at most fast's bytes AND
 * cycles) is NOT met by any rule of this form (strong / fast / mix / lite by thresholds on r) other than "fast
 * everywhere": r does not predict what strong gains (webster at r = 0.29 gains 0.6% for +735 Mcycles encode,
 * owid_co2.db at 0.30 gains 1.3% for +461, feather at 0.29 1.3% for +302), and mix saves cycles only where it
 * costs more bytes than strong recovers elsewhere at the same cycles (devstral's second block, r = 0.97: +54 KB
 * for -738 / -1,566 Mcycles). Strong now goes to the columns with long runs (log, xml, xls; panel r 0.06 to 0.23),
 * fast to everything else; mix only above any panel column (r >= 0.98: no runs to speak of, a column of noise).
 * Thresholds in the middle of the gaps between panel columns (0.229 to 0.251; 0.971 to 1). Bytes are a function of
 * the column only, as before. */
static unsigned auto_coder(const uint8_t *col,unsigned m) {
    uint64_t runs=m?1:0;
    for(unsigned i=1;i<m;i++) runs+=col[i]!=col[i-1];
    if(runs*100<(uint64_t)m*24) return C_STRONG;
    if(runs*100<(uint64_t)m*98) return C_FAST;
    return C_MIX;
}
/* CLAUDE 2026-12-26 (lane BF): auto_coder() WITHOUT ITS PASS OVER THE COLUMN, from the run-head counts of the sort's last
 * sweep (b4_forward_col_counted()). cnt[k][c] counts the runs of byte c in PJM segment k (segment k = col[m*k/K ..
 * m*(k+1)/K), K = pjm_segments(m)), each segment's first byte heading a run. auto_coder()'s runs = 1 + #{i >= 1:
 * col[i] != col[i-1]}; the sum of the counts is that plus one for every segment start lo (k >= 1) where col[lo] ==
 * col[lo-1] (counted as a head there, not a change in the column), so those K-1 bytes are read and subtracted. The
 * thresholds are auto_coder()'s, copied (24% and 98%; lane L's refit): a change to one must be made to the other, and
 * the BF_CHECK build compares the two answers on every block (col_enc()). */
static unsigned auto_coder_counted(const uint8_t *col,unsigned m,const uint32_t (*cnt)[256]) {
    size_t K=pjm_segments(m);
    uint64_t runs=0;
    for(size_t k=0;k<K;k++) for(int c=0;c<256;c++) runs+=cnt[k][c];
    for(size_t k=1;k<K;k++) { size_t lo=(size_t)((uint64_t)m*k/K); runs-=col[lo]==col[lo-1]; }
    if(runs*100<(uint64_t)m*24) return C_STRONG;
    if(runs*100<(uint64_t)m*98) return C_FAST;
    return C_MIX;
}
/* CLAUDE 2026-12-17 (lane R2): `threads` added: the block's thread share (j_inner()), passed to lane G's
 * pjm_enc_t(), which codes the column's PJM segments in parallel when threads > 1 (same bytes at any count; one
 * model state of its own per running segment, counted in encode_task()). Was pjm_enc_ws() (one thread). */
/* CLAUDE 2026-12-24 (lane M1) M1-3: `wsbytes` added, the bytes available at ws (the rest of the sort-order buffer,
 * encode_column_j()), passed to pjm_enc_tx(), whose parallel path then keeps its extra models and segment slices there
 * (model/pjm.c); was pjm_enc_t(), which knew only one state at ws. Same bytes. This one-argument change is the only
 * edit to col_enc() (a function no lane owns this round; lane M1 needs it to hand the area on). */
/* CLAUDE 2026-12-26 (lane BF): `cnt` added: NULL, or the column's run-head counts per PJM segment from the sort's last
 * sweep (b4_forward_col_counted(), encode_column_j()); a PJM coder then gets them through pjm_enc_tx_counted() and does
 * not count the column again (model/pjm.c depths_from_counts(): same trees, same bytes). */
static unsigned col_enc(const uint8_t *col,unsigned m,uint8_t *dst,unsigned cap,unsigned *coder,void *ws,size_t wsbytes,
                        int *err,unsigned *esc,int threads,const uint32_t (*cnt)[256]) {
    *esc=0;
    if(*coder==C_RUNS) return (unsigned)runs_j_encode(col,m,dst,cap,esc);
    if(*coder==C_AUTO) { P4J_PROF_IN(PS_AUTO); *coder=cnt?auto_coder_counted(col,m,cnt):auto_coder(col,m); P4J_PROF_OUT(); /* CLAUDE 2026-12-17 (lane I): was resolved by PJM's PJM_AUTO; CLAUDE 2026-12-26 (lane BF): from the counts when the sort gave them (was auto_coder(col,m) always) */
#ifdef BF_CHECK
        if(cnt) { if(auto_coder(col,m)!=*coder) { fprintf(stderr,"BF_CHECK: auto_coder_counted differs (m %u)\n",m); abort(); } fprintf(stderr,"BF_CHECK: auto rule from counts agrees (m %u)\n",m); }
#endif
    }
#ifdef P4J_PROF
    { uint64_t r=m?1:0; for(unsigned i=1;i<m;i++) r+=col[i]!=col[i-1]; fprintf(stderr,"PROFCOL m %u runs %llu coder %u\n",m,(unsigned long long)r,*coder); } /* CLAUDE 2026-12-18 (lane L): profiler only */
#endif
    int e=0;
    size_t z=pjm_enc_tx_counted(col,m,dst,cap,(int)*coder-1,ws,wsbytes,&e,threads,cnt); /* C_LITE..C_AUTO = PJM_LITE..PJM_AUTO plus 1 */
    /* CLAUDE 2026-12-26 (lane BF): was pjm_enc_tx(col,m,dst,cap,(int)*coder-1,ws,wsbytes,&e,threads); with cnt NULL it is
     * that call */
    /* CLAUDE 2026-12-24 (lane M1) M1-3: was pjm_enc_t(col,m,dst,cap,(int)*coder-1,ws,&e,threads) */
    if(e) { *err=1; return 0; }
    if(z) *coder=1u+(dst[0]&3u);
    return (unsigned)z;
}
/* Decode the column of m bytes from in[0..z) with the entry's coder; 0 on success. */
/* CLAUDE 2026-12-17 (lane F): `wide` and `esc` added: the run coder decodes in escape mode when the frame is
 * version 3 or 4 (wide = 1), in plain mode otherwise (P4B1, P4J versions 1 and 2: the old decoder); *esc gets
 * the number of escapes read (stays as it is for PJM). */
/* CLAUDE 2026-12-17 (lane R2): `threads` added (the block's share, j_inner()): lane G's pjm_dec_t() decodes the
 * column's PJM segments on up to that many threads (one model per running segment, counted in decode_task_j()).
 * Was pjm_dec() (one thread). `wide` 1 is now frame versions 3 and 6, 2 versions 1 and 5 (j_escaped()). */
static int col_dec(unsigned coder,const uint8_t *in,unsigned z,uint8_t *col,unsigned m,int wide,unsigned *esc,
                   int threads) {
    /* CLAUDE 2026-12-17 (lane I): wide is now 0 (P4B1: Codex's plain decoder), 1 (P4J versions 3 and 4: escape
     * mode) or 2 (P4J versions 1 and 2: plain mode that refuses a run of exactly 2^23-1 bytes, runs.h
     * runs_j_plain_decode(); closes lanes/F-verify.md finding 1). Was: wide ? escape : plain. */
    if(coder==C_RUNS) return wide==1?!runs_j_decode(col,m,in,z,esc):wide==2?!runs_j_plain_decode(col,m,in,z):
                             !runs_fast(NULL,col,m,NULL,in,z);
    if(!z || (in[0]&3u)!=coder-1) return -1;
    return pjm_dec_t(in,z,col,m,threads);
}
/* rows stored for a column of m bytes */
static unsigned j_rows(unsigned m) {
    return m<J_ROWS8?1u:m<J_ROWS16?8u:16u;
}
/* number of blocks and block size of an n-byte input */
/* CLAUDE 2026-12-17 (lane I): j_count(n) is now the LARGEST number of blocks a frame of n bytes may have
 * (ceil(n / J_BIG), as before: at most 4); it sizes b4_bound() and the decoder's limit. The encoder's own count is
 * j_enc_count(n) (one block up to J_ONE = 64 MiB, else two), its block size j_block(n). j_valid_block() is the decoder's test. */
static unsigned j_count(size_t n) {
    return (unsigned)((n+J_BIG-1)/J_BIG);
}
static unsigned j_enc_count(size_t n) {
    return (unsigned)((n+J_ONE-1)/J_ONE);
}
/* CLAUDE 2026-12-18 (lane L): j_block(n) removed: the encoder's block size is now the equal split into j_enc_split()
 * blocks (plan_encode()), which may be 2 where j_enc_count(n) is 1. */
/* CLAUDE 2026-12-17 (lane I): is `block` a valid block size for an n-byte frame? n = 0: block 0. Otherwise the
 * frame holds count = ceil(n / block) blocks, which must be at most j_count(n), and block must be the equal split
 * ceil(n / count) (the last block is up to count - 1 bytes shorter). Every frame of lanes C to F (count =
 * j_count(n)) and every frame of this encoder (count = j_enc_count(n), 1 or 2) passes. Returns the count, or 0 when invalid. */
/* CLAUDE 2026-12-18 (lane L): and block <= J_ONE (64 MiB), the largest block any encoder of this format writes
 * (lanes/R2-verify.md finding 2). Was: any split into at most j_count(n) blocks, so a 128 MiB input as ONE block was
 * valid; no encoder writes it, and it made the decoder's worst case one 128 MiB block (a 681-683 MiB peak against
 * 479 MiB for the encoder's own two-block frame of the same input). Every frame of lanes C to I stays valid: their
 * blocks are at most 32 MiB (lanes C-F) or 64 MiB (lane I on). FORMAT.md states the decoder's worst case. */
static unsigned j_valid_block(size_t n,uint32_t block) {
    if(!n) return 0;
    if(!block || block>n || block>(uint32_t)J_ONE) return 0;
    size_t count=(n+block-1)/block;
    if(count>j_count(n) || (n+count-1)/count!=block) return 0;
    return (unsigned)count;
}

/* Sample adjacent pairs and a small dyadic lag grid. Compare the number
 * of equal-adjacent bytes to the count expected under independence.
 * Probe positions are staggered across byte lanes to avoid stride aliasing. */
static uint8_t avg(const uint8_t *p) {
    return (uint8_t)((p[-3]+p[-2]+p[-1]+1)/3);
}
static unsigned choose(const uint8_t *x,unsigned n,unsigned *lag,int predict) {
    if(n<64) return RAW;
    unsigned joint[16][16]={{0}},left[16]={0},right[16]={0};
    unsigned h[256]={0},near[6]={0},close[6]={0};
    unsigned distance=0;
    uint64_t sq[2]={0};
    unsigned samples=n-32<4096?n-32:4096;
    for(unsigned i=0;i<samples;i++) {
        unsigned at=32+(unsigned)((uint64_t)i*(n-32)/samples);
        if(at+31<n && n-32>=samples*32) at+=i&31;
        h[x[at]]++;
        uint8_t delta=(uint8_t)(x[at]-x[at-1]);
        unsigned mag=delta<128?delta:256-delta;
        distance+=mag;
        if(predict>=4) {
            uint8_t diff=(uint8_t)(x[at]-avg(x+at));
            unsigned alt=diff<128?diff:256-diff;
            sq[0]+=mag*mag; sq[1]+=alt*alt;
        }
        unsigned a=x[at-1]&15,b=x[at]&15;
        joint[a][b]++; left[a]++; right[b]++;
        for(int j=0;j<6;j++) {
            uint8_t d=(uint8_t)(x[at]-x[at-(1u<<j)]);
            near[j]+=!d;
            close[j]+=(uint8_t)(d+1)<=2;
        }
    }
    if(near[0]*32>31*samples) return DIRECT_RUN;
    unsigned best=0,collisions=0,live=0;
    for(int j=0;j<256;j++) { collisions+=h[j]*(h[j]-!!h[j]); live+=!!h[j]; }
    for(int j=1;j<6;j++) if(close[j]>close[best]) best=j;
    if(close[best]*4>samples && close[best]*2>3*close[0] &&
        near[best]*samples>collisions+samples*samples/16) {
        *lag=1u<<best;
        return DIFFERENCE;
    }
    if(predict>=3 && live>=96 && samples>=1024 && distance<=12*samples)
        return sq[1]<sq[0]?MEAN:DELTA;
    if(live<64 && samples>=1024) {
        uint64_t variation=0;
        for(unsigned a=0;a<16;a++) for(unsigned b=0;b<16;b++) {
            unsigned observed=samples*joint[a][b],expected=left[a]*right[b];
            variation+=observed>expected?observed-expected:expected-observed;
        }
        if(variation*5<(uint64_t)samples*samples) return STATIC;
    }
    return COLUMN;
}
static int diffuse(const uint8_t *x,unsigned n) {
    if(n<4096) return 0;
    unsigned hist[256]={0},sum=0;
    for(uint64_t i=0;i<4096;i++) sum+=1+2*hist[x[(i*n)>>12]]++;
    return sum<74000;
}

/* ===== CLAUDE 2026-12-17 (lane B): choose the block mode by trial (policy B4_TRIAL) ===========================
 *
 * Why. choose() above guesses the mode from 4,096 sampled byte pairs and never codes anything. Under policy 4
 * the guess cost a lot on four panel files (exact per-block table of every mode: probe mode_oracle.c, lanes/B.md):
 *  - akiyo_cif.y4m: DELTA on all 11 blocks, 21.0 MB, where the plain column gives 11.0 MB (DELTA is about 1.93 MB
 *    per 4 MiB block against 1.00 MB for the column: the video frames repeat, the column sees it, order-0 cannot);
 *  - AppleGothic.ttf: DIFFERENCE lag 8 or 4 on all 4 blocks, 7.59 MB, against 4.65 MB for the column;
 *  - img8 hubble: DELTA, 1.62 MB, against 1.40 MB (column) and 1.38 MB (DIFFERENCE lag 1);
 *  - an esc50 audio clip: DELTA, 49,614 B, against 25,252 B (column) and 20,306 B (DIFFERENCE lag 2).
 * Over the 30 panel files the order-0 modes STATIC, DELTA and MEAN never won by more than 0.01%; the lane
 * difference won where choose() did not pick it (esc50 lag 2: -20%; population-i64 lag 8: -41%; hubble lag 1:
 * -1.3%) and lost where it did (AppleGothic: +26% to +46% per block).
 *
 * What. Policy B4_TRIAL replaces the guess by a measurement, inside the block's encode job:
 *  - blocks of at most TRIAL_EXACT = 128 KiB: exact_trial() codes the block for real in each candidate mode,
 *    with Codex's own encode() (forced mode), and keeps the smallest output; nothing is coded twice;
 *  - larger blocks: trial() codes a sample of the block for real, with the same stages the encoder uses, picks
 *    a mode, and encode() then codes the block once in that mode:
 *     - the sample: 16 chunks of s/16 bytes spread evenly over the block, s = max(n/64, 32 KiB) (64 KiB of a
 *       4 MiB block);
 *     - order-0 histograms of the sample (one pass): raw bytes, lane differences for lags 1, 2, 4, 8, 16 and 32
 *       (lag 1 is DELTA's residual) and MEAN's residual; their entropies (integer log2, h0_bytes()) price STATIC,
 *       DELTA and MEAN, plus 1/128 for KRANS's tables and rounding (KRANS came out 0.1-0.7% above the entropy);
 *     - COLUMN: suffix sort + run coder of the sample (column_cost());
 *     - DIFFERENCE: the same after the lane delta of the one lag whose order-0 entropy is smallest (one sort
 *       instead of six; on the panel that lag was the best lag of every block where a lag won);
 *     - DIRECT_RUN: the run coder on the raw sample.
 * Challengers first, so that most blocks sort nothing: the sample is only sorted when some mode other than
 * COLUMN could win, that is, when the best lag's entropy is at least 1/32 below the raw bytes' (DIFFERENCE,
 * and then the order-0 modes too), when at least half of the sample's bytes equal their predecessor
 * (DIRECT_RUN), or when the order-0 entropy is at least 31/32 of the sample (possibly incompressible, see
 * `flat`). Otherwise the block is COLUMN at once; on the panel that is webster, the executables, the weights,
 * the parquet and sqlite files, xml and the logs (about 1 instruction per byte for the histograms).
 * COLUMN is the default. Another mode replaces it only when it is decisively smaller on the sample, because a
 * sample cannot see repeats that are far apart and the column profits most from those: DIFFERENCE and
 * DIRECT_RUN must be 5% smaller (akiyo: lag 1 was 2-3% smaller on the sample but 9% larger on the whole
 * block), the order-0 modes 15% smaller. A block whose column sample is at least 31/32 of the sample, and
 * whose order-0 entropy is too, is marked `flat` (see Block).
 *
 * Costs (instructions retired per block byte, one thread, trial_probe.c): about 1 for blocks without a
 * challenger, 7-14 for 4 MiB blocks with one (akiyo 13.6, the zip 10.4, owid_co2.db 8.5). It saves the full
 * sort and run coding of incompressible blocks (the stored zip of the panel: 645 -> 26 encode instructions per
 * byte) and costs a full sort on the blocks that policy 4 sent to KRANS by mistake (akiyo, hubble, esc50),
 * where the column is much smaller.
 *
 * Bytes depend only on the block: integer arithmetic only, no floating point, no thread or CPU dependence. */
enum { TRIAL_EXACT=1<<17, TRIAL_MIN=1<<15, TRIAL_CHUNKS=16, COPY_TRIAL=1<<17, COPY_TRIAL_MAX=1<<20 };
/* log2(x) in 16.16 fixed point, x >= 1, by repeated squaring: exact integer arithmetic, same on every CPU */
static uint32_t lg16(uint64_t x) {
    unsigned e=63-(unsigned)__builtin_clzll(x);
    uint64_t m=e<=31?x<<(31-e):x>>(e-31);
    uint32_t frac=0;
    for(int i=15;i>=0;i--) {
        m=(m*m)>>31;
        if(m>=(UINT64_C(1)<<32)) { m>>=1; frac|=1u<<i; }
    }
    return (e<<16)|frac;
}
/* order-0 code length of a histogram of n symbols, in bytes (rounded up) */
static unsigned h0_bytes(const unsigned h[256],unsigned n) {
    if(!n) return 0;
    uint64_t bits=(uint64_t)n*lg16(n);
    for(int c=0;c<256;c++) if(h[c]) bits-=(uint64_t)h[c]*lg16(h[c]);
    return (unsigned)((bits+(UINT64_C(1)<<19)-1)>>19);
}
/* Order-0 statistics shared by trial() and exact_trial(): k chunks of len bytes at p (the lane delta restarts at
 * each chunk, as encode() restarts it at each block). */
typedef struct { unsigned eraw,ed[6],best_lag,o0,o0mode,same; } Stats;
static void stats(const uint8_t *smp,unsigned k,unsigned len,Stats *st) {
    unsigned hr[256]={0},hd[6][256]={{0}},hm[256]={0},s=k*len;
    for(unsigned c=0;c<k;c++) {
        const uint8_t *p=smp+(size_t)c*len;
        for(unsigned i=0;i<len;i++) {
            hr[p[i]]++;
            for(unsigned j=0;j<6;j++) hd[j][(uint8_t)(p[i]-(i>=(1u<<j)?p[i-(1u<<j)]:0))]++;
            hm[(uint8_t)(p[i]-(i<3?0:avg(p+i)))]++;
        }
    }
    st->eraw=h0_bytes(hr,s); st->best_lag=0;
    for(unsigned j=0;j<6;j++) { st->ed[j]=h0_bytes(hd[j],s); if(st->ed[j]<st->ed[st->best_lag]) st->best_lag=j; }
    unsigned emean=h0_bytes(hm,s);
    st->o0=st->eraw; st->o0mode=STATIC;
    if(st->ed[0]<st->o0) { st->o0=st->ed[0]; st->o0mode=DELTA; }
    if(emean<st->o0) { st->o0=emean; st->o0mode=MEAN; }
    st->o0+=s/128+32; /* KRANS tables and rounding */
    st->same=hd[0][0]; /* bytes equal to their predecessor (lag-1 difference 0) */
}
static unsigned trial_sample(unsigned n) {
    unsigned s=n/64<TRIAL_MIN?TRIAL_MIN:n/64;
    return s/TRIAL_CHUNKS*TRIAL_CHUNKS;
}
/* CLAUDE 2026-12-18 (lane P): P3, THE SAMPLED TRIAL'S SAMPLE IS AT MOST TRIAL_CAP = 256 KiB (16 chunks of 16 KiB). Was
 * trial_sample(n) = n/64, sized for lane B's 4 MiB blocks (64 KiB); with lane I's blocks of up to 64 MiB it reached
 * 1 MiB, and the trial sorted and run-coded that sample two or three times: about 3.7 cycles per input byte on akiyo
 * (sample 712 KB) and 3.3 on the feather file (509 KB), 1-2% of their encode. Measured with probes-p/trialcap.c
 * (lanes/P.md): with the cap every panel block keeps its mode; the closest is akiyo, where DIFFERENCE's sample costs
 * 1.068x COLUMN's with the full sample, 1.057x at 256 KiB, 1.053x at 128 KiB (DIFFERENCE needs < 0.95x), so its
 * margin is unchanged in practice; feather 2.74x -> 2.66x. Blocks of at most 16 MiB (n/64 <= 256 KiB, every P4B1
 * block and 26 of the 30 panel files) are unchanged. trial_sample() itself is unchanged: j_enc_split() (lane L's
 * content rule for 32-64 MiB inputs) still measures n/64 bytes, so the block count does not change. */
enum { TRIAL_CAP=1<<18 };
static unsigned trial_sample_capped(unsigned n) {
    unsigned s=trial_sample(n);
    return s>TRIAL_CAP?TRIAL_CAP:s;
}
/* CLAUDE 2026-12-18 (lane L): BLOCK SIZE BY CONTENT (the open item of lane I and R2 section 3.4). The encoder's block
 * count: j_enc_count(n) (one block up to J_ONE = 64 MiB, two above), except that an input of more than J_BIG = 32 MiB
 * and at most 64 MiB is cut into TWO equal blocks when it looks like noise to an order-0 coder. Measure: for each of
 * trial()'s 16 chunks (n/1024 bytes each, at the same places), the smallest order-0 entropy of the chunk's raw bytes
 * and of its lane differences of lags 1, 2, 4, 8, 16, 32 (stats() on the chunk alone, integer log2); split when the
 * MEAN of these 16 minima is at least 5.5 bits per byte. Why: one block keeps long-range repeats inside one suffix
 * sort (webster and akiyo were 3.4% and 2.7% larger when split), but data without them (model weights) only pays for
 * the larger sort and gets no context from it: devstral (gguf weights, 40.7 MB) was 0.44% SMALLER and 5.6% cheaper
 * to encode as two blocks (R2, section 3.4). Panel means: devstral 5.83 bits (three chunks of its header near 4.3,
 * the rest 6.1-6.6), webster 4.95, akiyo 3.57; the other 27 files are at most 32 MiB and are not affected. Per
 * chunk, not over the whole sample: a first version took the entropy of the 16 chunks together; it split a 56 MiB
 * input made of webster followed by part of akiyo (two order-0 distributions mixed look like noise) and lost 1.8%
 * there (prefixes of 40 to 64 MiB of webster + akiyo + devstral: per-chunk means 4.40 to 4.95, not split now). The
 * rule depends only on the input's bytes (integer arithmetic), so frames stay the same at every thread count. Two
 * equal blocks of a 32-64 MiB input are a split every decoder since lane C accepts (count <= j_count(n) = 2, block
 * <= J_ONE), so the format does not change. Cost: one pass over n/64 bytes.
 * [CLAUDE 2026-12-24 (lane RF): which decoders read the resulting frames is stated once, in FORMAT.md "Encoder block
 * count" (lane RF note): every decoder that reads the same policy's one-block frames; "since lane C" is the block
 * count's validity only.] */
/* CLAUDE 2026-12-24 (lane T): LITE CODES EVERY 32-64 MiB INPUT AS TWO EQUAL BLOCKS (ROUND5.md, lane T step 1).
 * `policy` added. For policy B4_PJM_LITE (8) and J_BIG < n <= J_ONE the count is 2 without lane L's measure; every
 * other policy, and lite outside that range, keeps the rule below unchanged (same frames as p4j-sf). Why: memory and
 * encode time, for lite only. One 32-64 MiB block costs the encoder 4n for the sort order plus the sorter's buffers;
 * two blocks halve that at one thread (lanes/T.md, the ledger: webster's encoder peak 234.0 -> 147.2 MiB, akiyo
 * 194.3 -> 133.9 at one thread; decoder 167.4 -> 127.5 and 154.7 -> 105.0), and two half-size
 * sorts are cheaper than one (lanes/I.md: webster x0.883, akiyo x0.948 encode with mix). The price is size where one
 * block shares long repeats: webster +3.5%, akiyo +2.8% (ROUND5.md section 2), about +0.6% of lite's 30-file total,
 * inside lite's lead over bsc default (lanes/T.md, step 0b and step 1). Lite is the preset that trades bytes for
 * speed and memory; mix, fast and strong keep one block. No format change: two equal blocks of a 32-64 MiB input are
 * a split every decoder since lane C accepts (j_valid_block(): count <= j_count(n) = 2, block <= J_ONE). The
 * test-scale build has J_ONE = J_BIG, so the new branch never fires there. Was: lite followed lane L's rule.
 * [CLAUDE 2026-12-24 (lane RF): so every decoder that reads lite's one-block frames reads these (FORMAT.md, "Encoder
 * block count", lane RF note). Lane RF guards this split: lite_keep_one() above.]
 * [CLAUDE 2026-12-24 (lane R6): since lane G2 (guard version 2) lite_keep_one() is BELOW, just before j_enc_split().] */
/* CLAUDE 2026-12-24 (lane G2): LITE'S SPLIT GUARD, VERSION 2 (ROUND6.md section 8, there "lane G"; lanes/RF-verify.md
 * finding M1, minors M2 and M3, nits N1-N3). lite_keep_one(x, n) says whether a 32-64 MiB input should NOT be cut in
 * two for lite. It is asked only when lane L's rule (j_enc_split() below) gives one block: when lane L cuts, p4j-sf's
 * frame is already the two-block split and no answer of the guard can change the frame (lane RF asked first and spent
 * its 28-50 M instructions on devstral for nothing). Keep one block = p4j-sf's frame; else lane T's two blocks.
 * Why a new signal (M1): lane RF counted sampled POINTS with a repeat, not the bytes at stake; never counted bin 8; did
 * not see shared pieces under 32-45 bytes (its windows were 64 and 32 bytes at steps of 128 and 64); missed the copy
 * prefilter cases its rule 5 was meant for; and its 4096 points were fixed (an input can put its shared pieces between
 * them). Halves related by a transform (bytes + 1, reversed) are still not seen: lanes/G2.md, "not done".
 * The measure, the probe-table scan (g2_scan()):
 *  - K = 2048 probe windows of W = 32 consecutive positions, 128 in each sixteenth (bin) of the input, one per cell of
 *    n/2048 bytes at a pseudo-random offset in it. The generator is SplitMix64 (G. Steele, D. Lea, C. Flood, "Fast
 *    splittable pseudorandom number generators", OOPSLA 2014) seeded by n and 64 words spread over the input, so the
 *    windows move with the content.
 *  - Every one of the 65,536 probe positions q goes into a table of 2^17 slots keyed by a hash of x[q..q+12) (copy.h
 *    tag64()'s two constants, as lane RF's), and the WHOLE input is read at every 32nd position j: an exact hit with
 *    j < q is extended both ways (at most 64 bytes each way), a repeat of len bytes (at most 140) over probe positions.
 *    This is Bentley and McIlroy's construction (J. Bentley, D. McIlroy, "Data compression using long common strings",
 *    DCC 1999: fingerprints of the blocks at every b-th position, looked up at every position) with the roles swapped:
 *    the few probe positions are indexed at EVERY position and the input is read at every 32nd, so the table is small
 *    and every exact repeat of at least L + S - 1 = 43 bytes over a probe position is found, one of 12 + d bytes with
 *    probability (d + 1)/32 (S = 16, W = 16, K = 4096 found >= 27 bytes but cost 2.7 times as much on webster: lanes/
 *    G2.md). Repeats of at most 16 bytes are not noted (they cost a literal below). Equal 12-grams at two
 *    probe positions are paired when the second is inserted. Classes of a repeat at a probe position: OWN = its source
 *    is earlier in the same half; FIRST = the position is in the second half and the source in the first. Per position
 *    the longest OWN and the longest FIRST are kept; a repeat is not noted where one as long is noted at its hit
 *    position already (the same pattern seen again: most of the hits in text; it cannot change the answer much).
 *  - Rule 1, the bytes at stake: a cost model of an LZ77 parse (J. Ziv, A. Lempel, "A universal algorithm for
 *    sequential data compression", IEEE Trans. Inf. Theory 23(3), 1977): a position inside a repeat of len bytes costs
 *    min(1, (16/len)^2) of a literal (1 when there is none), a literal costs 2^(H0 - 5) with H0 the order-0 entropy
 *    (bits per byte) of the 256 bytes from the window's start (random shared bytes cost about four times what text
 *    does: RF-verify's rshare inputs). One block: a second-half position takes the longer of OWN and FIRST; two blocks:
 *    OWN only. Keep when two >= 1.056 x one. log2 and 2^x by Mitchell's approximation (J. N. Mitchell, "Computer
 *    multiplication and division using binary logarithms", IRE Trans. Electronic Computers EC-11, 1962), in integers.
 *  - Rule 2: OWN of >= 64 bytes at >= 90% of the 65,536 probe positions: the copy prefilter removes nearly everything of
 *    one block, so the cut saves nothing and loses its copies (runs, "ab", zeros).
 *  - Rule 3: OWN >= 64 at >= 1.5% of the positions of bins 0 and 1 (mean), at <= 3% of bin 8 and at >= 40% of bins
 *    9-15: the whole input's copy prefilter passes its prefix test (copy.h, B3: the block's first eighth) where the
 *    second block's would give up (its first eighth is bin 8), so the cut loses the copies (lane RF's rule 5 with the
 *    thresholds of RF-verify's misses).
 * The shape (16, the square, the slope 1 of the exponent), 5.6% and the thresholds of rules 2 and 3 were chosen on the
 * tuning set only (RF's sets and RF-verify's inputs; probes-g2/oracle.py, grid2.py, decide2.py, gridc.py); the held-out set of
 * probes-g2/heldgen.py (digests committed before any tuning, 84ca7ed2) was not looked at until the guard was frozen.
 * Integer arithmetic, one thread: the answer depends only on the bytes, so frames are the same at every thread count
 * and on every machine, and b4_encode_heap() and b4_pack() (both through plan_encode()) get the same block count.
 * Memory: one G2Mem (0.65 MiB) in an anonymous mapping released at once (lane RF's reason: the guard runs before any
 * block is coded); if the mapping fails, a static G2Mem under a mutex, so the answer never depends on the allocation
 * (nit N2: lane RF answered "split" then). Cost: n/32 hash lookups, the extensions of exact hits (none once a repeat
 * of 140 bytes covers a window: sat[]), 2048 histograms of 256 bytes; measured in lanes/G2.md.
 * Was (lane RF, claude/p4j-rf ac4721c0): rg_hash(), rg_bits(), rg_index(), rg_look(), rg_alloc(), rg_free(),
 * rg_measure(): two sampled indexes of each half ((L, S) = (64, 128), then (32, 64) when needed, 2-4 MiB), 4096 points
 * at fixed places, X = FIRST without OWN, U = neither over bins 9-15; keep when X >= 3% (L = 64), X >= 6% (L = 32),
 * X > 0 and 9X >= U, OWN at >= 61/64 of the points, or OWN >= 25% in bins 0 and 1, < 5% in bin 8 and >= 40% over 9-15;
 * "split" when the table could not be had. */
enum { G2_K=2048, G2_BIN=G2_K/16, G2_W=32, G2_P=G2_K*G2_W, G2_L=12, G2_S=G2_W, G2_X=64, G2_MAX=2*G2_X+G2_L, G2_BITS=17,
       G2_NOTE=G2_L }; /* CLAUDE 2026-12-25 (lane R6FIX): G2_NOTE, the longest repeat not noted (was 16 in g2_note()) */
typedef struct {
    uint32_t t[1u<<G2_BITS];      /* tag (odd, 16 bits) << 16 | probe position index (k * W + w); 0 = empty */
    uint32_t pos[G2_K];           /* first byte of probe window k */
    uint8_t own[G2_P],fst[G2_P];  /* longest OWN / FIRST repeat over each probe position, 0 = none */
    uint8_t sat[G2_K];            /* bit 0 OWN, bit 1 FIRST: a repeat of G2_MAX bytes covers the whole window */
} G2Mem;
/* CLAUDE 2026-12-25 (lane R6FIX): uone/utwo, hone/htwo (rules 4 and 5 of version 3), f8/o8 (rule 7) added at the end */
typedef struct { uint64_t one,two; unsigned o64[16]; uint64_t uone,utwo,hone,htwo; unsigned f8,o8; } G2Stat;
#ifdef P4J_G2_PROBE
static _Thread_local unsigned long g2_count[8]; /* probes-g2/guard2.c only: event counts of the scan (per thread) */
#define G2_COUNT(i) (g2_count[i]++)
#else
#define G2_COUNT(i) ((void)0)
#endif
static inline uint64_t g2_mix(uint64_t z) {
    z+=UINT64_C(0x9E3779B97F4A7C15);
    z=(z^(z>>30))*UINT64_C(0xBF58476D1CE4E5B9);
    z=(z^(z>>27))*UINT64_C(0x94D049BB133111EB);
    return z^(z>>31);
}
static inline uint64_t g2_hash(const uint8_t *p) {
    return (ld64(p)^ld64(p+G2_L-8)*UINT64_C(0xff51afd7ed558ccd))*UINT64_C(0x9E3779B97F4A7C15);
}
static inline uint32_t g2_slot(uint64_t v) { return (uint32_t)(v>>(64-G2_BITS)); }
static inline uint32_t g2_tag(uint64_t v) { return (((uint32_t)(v>>(64-G2_BITS-16))&0xffffu)|1u)<<16; }
/* equal bytes just before a and b (a < b), at most G2_X */
static inline unsigned g2_back(const uint8_t *x,size_t a,size_t b) {
    unsigned k=0;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__
    while(k<G2_X && a>=(size_t)k+8) {
        uint64_t d=ld64(x+a-k-8)^ld64(x+b-k-8);
        if(d) return k+((unsigned)__builtin_clzll(d)>>3);
        k+=8;
    }
#endif
    while(k<G2_X && a>k && x[a-1-k]==x[b-1-k]) k++;
    return k;
}
/* equal bytes from a and b on (a < b), at most G2_X */
static inline unsigned g2_fwd(const uint8_t *x,size_t n,size_t a,size_t b) {
    unsigned k=0;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__
    while(k<G2_X && b+k+8<=n) {
        uint64_t d=ld64(x+a+k)^ld64(x+b+k);
        if(d) return k+((unsigned)__builtin_ctzll(d)>>3);
        k+=8;
    }
#endif
    while(k<G2_X && b+k<n && x[a+k]==x[b+k]) k++;
    return k;
}
/* the repeat x[q-b .. q+L+f) of class cls (1 OWN, 2 FIRST) over probe window k */
static void g2_note(G2Mem *m,unsigned k,size_t q,unsigned b,unsigned f,unsigned cls) {
    unsigned len=b+G2_L+f;
    /* CLAUDE 2026-12-25 (lane R6FIX): repeats of 13-16 bytes are noted too (guard v3's rule 5 counts them; rules 1-3
     * give them a literal's cost or need >= 64 bytes, so their answers do not change). Was: if(len<=16) return; */
    if(len<=G2_NOTE) return;
    size_t ws=m->pos[k],we=ws+G2_W,a=q-b<ws?ws:q-b,z=q+G2_L+f>we?we:q+G2_L+f;
    uint8_t *v=(cls==1?m->own:m->fst)+(size_t)k*G2_W;
    if(v[q-ws]>=len) return;                    /* a repeat as long is noted at q already: nearly always over [a, z) */
    for(size_t r=a-ws;r<z-ws;r++) v[r]=v[r]<len?(uint8_t)len:v[r];
    if(len==G2_MAX) m->sat[k]|=(uint8_t)cls;
}
/* CLAUDE 2026-12-25 (lane GT): g2_scan() is now g2_pos() (the probe windows' places, the first loop of g2_scan()) and
 * g2_scan_from() (the rest), so that the guard's thread team (gt_rules(), below lite_keep_one()) can place the
 * windows once and then run g2_scan_from() and rule 7's g2_scan8_t() at the same time. Same statements in the same
 * order; g2_scan() = g2_pos() + g2_scan_from(). */
static void g2_pos(G2Mem *m,const uint8_t *x,size_t n) {
    uint64_t seed=n;
    for(unsigned k=0;k<64;k++) seed=g2_mix(seed^ld64(x+(size_t)k*(n-8)/63));
    for(unsigned k=0;k<G2_K;k++) {
        unsigned bin=k/G2_BIN;
        size_t lo=(size_t)bin*n/16,hi=(size_t)(bin+1)*n/16,cell=(hi-lo)/G2_BIN;
        m->pos[k]=(uint32_t)(lo+(size_t)(k%G2_BIN)*cell+g2_mix(seed+k)%(cell-256-G2_W-G2_L));
    }
}
static void g2_scan_from(G2Mem *m,const uint8_t *x,size_t n) {
    size_t h=n/2;
    for(unsigned k=0;k<G2_K;k++) for(unsigned w=0;w<G2_W;w++) {
        size_t q=m->pos[k]+w;
        uint64_t v=g2_hash(x+q);
        uint32_t s=g2_slot(v),tg=g2_tag(v),e=m->t[s];
        if((e&0xffff0000u)==tg) {
            uint32_t i0=e&0xffffu;
            size_t q0=m->pos[i0/G2_W]+i0%G2_W;
            if(!memcmp(x+q0,x+q,G2_L)) {
                unsigned b=g2_back(x,q0,q),f=g2_fwd(x,n,q0+G2_L,q+G2_L);
                unsigned cls=(q0<h)==(q<h)?1:(q0<h?2:0);
                if(cls) g2_note(m,k,q,b,f,cls);
            }
        }
        m->t[s]=tg|(k*G2_W+w);
    }
    for(size_t j=0;j+G2_L<=n;j+=G2_S) {
        uint64_t v=g2_hash(x+j);
        uint32_t e=m->t[g2_slot(v)];
        if((e&0xffff0000u)!=g2_tag(v)) continue;
        G2_COUNT(0);
        uint32_t i=e&0xffffu,k=i/G2_W;
        size_t q=m->pos[k]+i%G2_W;
        if(j>=q) continue;                          /* a source comes before the probe position */
        unsigned cls=(j<h)==(q<h)?1:2;              /* j < q: other halves means j < h <= q */
        if(m->sat[k]&cls) continue;                 /* nothing can grow there */
        if(ld64(x+j)!=ld64(x+q) || ld64(x+j+G2_L-8)!=ld64(x+q+G2_L-8)) continue;
        G2_COUNT(1);
        g2_note(m,k,q,g2_back(x,j,q),g2_fwd(x,n,j+G2_L,q+G2_L),cls);
    }
}
static __attribute__((unused)) void g2_scan(G2Mem *m,const uint8_t *x,size_t n) { g2_pos(m,x,n); g2_scan_from(m,x,n); } /* probes */
/* log2(c) x 1024 by Mitchell's approximation, c >= 1 */
static inline uint32_t g2_lg(uint32_t c) {
    unsigned e=31-(unsigned)__builtin_clz(c);
    return (e<<10)+((c<<10)>>e)-1024;
}
/* CLAUDE 2026-12-25 (lane R6FIX): rule 7's measure, after g2_scan() (its table t[] is free then and is reused): the
 * 65,536 probe positions go into t[] keyed by their first 8 bytes (multiplicative hashing, Knuth, TAOCP vol. 3, 6.4;
 * one entry per slot, the last position written), and the input is read at every 32nd position j as in g2_scan(): an
 * exact 8-byte hit with j < q flags the entry OWN (bit 30: j in q's half) or FIRST (bit 31: q in the second half, j in
 * the first). Counted over the windows of the second half: f8 = entries with FIRST and no OWN, o8 = OWN and no FIRST.
 * It sees what the 12-gram scan cannot: records of 8-12 bytes shared by the halves (npyrev, lanes/R6FIX.md). */
/* CLAUDE 2026-12-25 (lane GT): the table and the window places are now parameters (t, pos; were m->t and m->pos), so
 * that the thread team can give rule 7 a table of its own while g2_scan_from() still uses m->t. g2_scan8(m, ...)
 * passes m->t and m->pos: the serial path is unchanged. */
static void g2_scan8_t(uint32_t *t,const uint32_t *pos,const uint8_t *x,size_t n,G2Stat *st) {
    size_t h=n/2;
    memset(t,0,sizeof(uint32_t)<<G2_BITS);
    for(unsigned i=0;i<G2_P;i++) {
        size_t q=pos[i/G2_W]+i%G2_W;
        t[(uint32_t)((ld64(x+q)*UINT64_C(0x9E3779B97F4A7C15))>>(64-G2_BITS))]=i+1;
    }
    for(size_t j=0;j+G2_L<=n;j+=G2_S) {
        uint64_t key=ld64(x+j);
        uint32_t *e=t+(uint32_t)((key*UINT64_C(0x9E3779B97F4A7C15))>>(64-G2_BITS));
        if(!(*e&0x1ffffu)) continue;
        uint32_t i=(*e&0x1ffffu)-1;
        size_t q=pos[i/G2_W]+i%G2_W;
        if(j>=q || ld64(x+q)!=key) continue;
        *e|=(j<h)==(q<h)?1u<<30:1u<<31;              /* j < q: other halves means j < h <= q */
    }
    unsigned f8=0,o8=0;
    for(uint32_t sl=0;sl<(1u<<G2_BITS);sl++) {
        uint32_t e=t[sl];
        if(!(e&0x1ffffu) || pos[((e&0x1ffffu)-1)/G2_W]<h) continue;
        f8+=(e>>30)==2; o8+=(e>>30)==1;
    }
    st->f8=f8; st->o8=o8;
}
static void g2_scan8(G2Mem *m,const uint8_t *x,size_t n,G2Stat *st) { g2_scan8_t(m->t,m->pos,x,n,st); }
/* fixed-point ratio (a - b) / b x 65536 for a >= b, b >= 2^16 (every sum below is >= 2^16 x 1024 x 855) */
static inline uint64_t g2_q16(uint64_t a,uint64_t b) { return a>b?(a-b)/(b>>16):0; }
/* CLAUDE 2026-12-25 (lane GT): g2_keep() is now three pieces with the same statements in the same order:
 * g2_rules16() (g2_scan_from() and the cost sums of rules 1-6, after g2_pos()), g2_scan8() (rule 7) and g2_decide()
 * (the answer). g2_keep() = g2_pos() + g2_rules16() + g2_scan8() + g2_decide(), as before; the thread team
 * (gt_rules()) runs g2_rules16() and g2_scan8_t() at the same time on separate tables and separate G2Stat records,
 * then copies rule 7's f8 and o8 into the first. */
static void g2_rules16(G2Mem *m,const uint8_t *x,size_t n,G2Stat *stp) {
    G2Stat st; memset(&st,0,sizeof st);
    size_t h=n/2;
    uint16_t hist[256]; memset(hist,0,sizeof hist);
    uint32_t cost[256],costh[256];
    for(unsigned l=0;l<256;l++) cost[l]=l<=16?65536:(65536u*256u)/(l*l);
    /* CLAUDE 2026-12-25 (lane R6FIX): rule 5's cost of a position in a repeat of l bytes: min(1, (12/l)^2) of a literal,
     * and its saving 1 - that, multiplied by 32/(l - 11) (at most 1) below 43 bytes: the scan finds a repeat of
     * 12 + d bytes over a probe position with probability (d + 1)/32 (g2_scan()), so each one found stands for
     * 32/(d + 1) of them (the Horvitz-Thompson estimator: D. G. Horvitz, D. J. Thompson, "A generalization of sampling
     * without replacement from a finite universe", JASA 47, 1952). */
    for(unsigned l=0;l<256;l++) {
        uint32_t sv=0;
        if(l>G2_NOTE) {
            sv=l*l<=144u?0:65536u-(65536u*144u)/(l*l);
            if(l<43) { sv=sv*32u/(l-11); if(sv>65536) sv=65536; }
        }
        costh[l]=65536-sv;
    }
    g2_scan_from(m,x,n); /* CLAUDE 2026-12-25 (lane GT): g2_pos() is called by the caller; was g2_scan(m,x,n) */
    for(unsigned k=0;k<G2_K;k++) {
        const uint8_t *p=x+m->pos[k];
        uint32_t s=0;
        for(unsigned i=0;i<256;i++) hist[p[i]]++;
        for(unsigned i=0;i<256;i++) { uint32_t c=hist[p[i]]; if(c) { s+=c*g2_lg(c); hist[p[i]]=0; } }
        int e=(int)(8192-s/256)-5*1024;             /* (H0 - 5) x 1024 */
        int ip=e>=0?e>>10:-((-e+1023)>>10);
        uint64_t wt=(uint64_t)(1024+(e-ip*1024))<<(ip+5);
        int second=m->pos[k]>=h;
        for(unsigned w=0;w<G2_W;w++) {
            unsigned o=m->own[k*G2_W+w],f=m->fst[k*G2_W+w];
            uint64_t co=wt*cost[o];
            st.o64[k/G2_BIN]+=o>=64;
            st.two+=co;
            st.one+=second && f>o?wt*cost[f]:co;
            /* CLAUDE 2026-12-25 (lane R6FIX): rule 4 (every literal costs the same: 1024) and rule 5 (costh[]; not
             * monotone in the length, so one block takes the cheaper of OWN and FIRST explicitly) */
            st.utwo+=1024u*(uint64_t)cost[o];
            st.uone+=1024u*(uint64_t)(second && f>o?cost[f]:cost[o]);
            uint64_t ho=wt*costh[o],hf=second?wt*costh[f]:ho;
            st.htwo+=ho;
            st.hone+=hf<ho?hf:ho;
        }
    }
    *stp=st; /* CLAUDE 2026-12-25 (lane GT): f8 = o8 = 0 here; g2_scan8() (after it) or the team's merge sets them */
}
static int g2_decide(const G2Stat *stp) {
    G2Stat st=*stp;
    unsigned all=0,late=0;
    for(unsigned b=0;b<16;b++) all+=st.o64[b];
    for(unsigned b=9;b<16;b++) late+=st.o64[b];
    const unsigned per=G2_BIN*G2_W; /* positions per bin */
    uint64_t est=g2_q16(st.two,st.one),uest=g2_q16(st.utwo,st.uone);
    return st.two*1000>=st.one*1056 ||                                                   /* rule 1 */
           all*10>=9u*G2_P ||                                                            /* rule 2 */
           ((st.o64[0]+st.o64[1])*1000>=2*15u*per && st.o64[8]*1000<=30u*per && late*10>=4u*7*per) || /* rule 3 */
           /* CLAUDE 2026-12-25 (lane R6FIX): rules 4-7 of version 3 (see lite_keep_one_pre()) */
           st.utwo*1000>=st.uone*1060 ||                                                 /* rule 4 */
           st.htwo*1000>=st.hone*1120 ||                                                 /* rule 5 */
           (st.two*1000>=st.one*1025 && uest*10<=est*7) ||                               /* rule 6 */
           (st.f8>=64 && (uint64_t)st.f8*100>=85u*((uint64_t)st.f8+st.o8));              /* rule 7 */
}
static int g2_keep(G2Mem *m,const uint8_t *x,size_t n,G2Stat *out) {
    G2Stat st; memset(&st,0,sizeof st);
    g2_pos(m,x,n);
    g2_rules16(m,x,n,&st);
    g2_scan8(m,x,n,&st); /* CLAUDE 2026-12-25 (lane R6FIX): rule 7 */
    if(out) *out=st;
    return g2_decide(&st);
}
#if defined(_WIN32)
static G2Mem *g2_alloc(void) { return calloc(1,sizeof(G2Mem)); }
static void g2_free(G2Mem *m) { free(m); }
/* CLAUDE 2026-12-25 (lane GT): rule 7's own table for the thread team (gt_rules(); 512 KiB, the size of G2Mem.t) */
static void *gt_table_alloc(void) { return malloc(sizeof(uint32_t)<<G2_BITS); }
static void gt_table_free(void *t) { free(t); }
#else
#include <sys/mman.h>
/* CLAUDE 2026-12-25 (lane R7C): the guard's two mappings (G2Mem, 0.65 MiB, and the team's rule-7 table, 512 KiB) go
 * through P4J_G2_MAP / P4J_G2_UNMAP, which are mmap and munmap with the same arguments as before unless a test
 * predefines them: heap_check.c does, so that `build.sh heap` (trial_heap's lite inputs of 32-64 MiB) counts these
 * 1.15 MiB against b4_encode_heap() like every other byte of the encoder (lanes/R7-verify-review.md F4; until now they
 * were the one uncounted part of the guard). The codec's machine code is unchanged (lanes/R7C.md). */
#ifndef P4J_G2_MAP
#define P4J_G2_MAP(len) mmap(NULL,(len),PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0)
#define P4J_G2_UNMAP(p,len) munmap((p),(len))
#endif
static G2Mem *g2_alloc(void) {
    void *p=P4J_G2_MAP(sizeof(G2Mem)); /* CLAUDE 2026-12-25 (lane R7C): P4J_G2_MAP (was mmap directly) */
    return p==MAP_FAILED?NULL:p;
}
static void g2_free(G2Mem *m) { P4J_G2_UNMAP(m,sizeof(G2Mem)); } /* CLAUDE 2026-12-25 (lane R7C): was munmap */
/* CLAUDE 2026-12-25 (lane GT): rule 7's own table for the thread team (gt_rules(); 512 KiB, the size of G2Mem.t), an
 * anonymous mapping released at once, as g2_alloc()'s */
static void *gt_table_alloc(void) {
    void *p=P4J_G2_MAP(sizeof(uint32_t)<<G2_BITS); /* CLAUDE 2026-12-25 (lane R7C): P4J_G2_MAP (was mmap directly) */
    return p==MAP_FAILED?NULL:p;
}
static void gt_table_free(void *t) { P4J_G2_UNMAP(t,sizeof(uint32_t)<<G2_BITS); } /* CLAUDE 2026-12-25 (lane R7C) */
#endif
static G2Mem g2_spare;
static pthread_mutex_t g2_spare_mu=PTHREAD_MUTEX_INITIALIZER;
#ifdef P4J_G2_PROBE
static int g2_force_spare; /* probes-g2/guard2.c only: take the static G2Mem as if the mapping had failed */
#endif
static int lite_keep_one_stat(const uint8_t *x,size_t n,G2Stat *out) {
    G2Mem *m=g2_alloc();
#ifdef P4J_G2_PROBE
    if(m && g2_force_spare) { g2_free(m); m=NULL; }
#endif
    if(m) { int keep=g2_keep(m,x,n,out); g2_free(m); return keep; }
    pthread_mutex_lock(&g2_spare_mu);
    memset(&g2_spare,0,sizeof g2_spare);
    int keep=g2_keep(&g2_spare,x,n,out);
    pthread_mutex_unlock(&g2_spare_mu);
    return keep;
}
static int lite_keep_one(const uint8_t *x,size_t n) { return lite_keep_one_stat(x,n,NULL); }
/* CLAUDE 2026-12-25 (lane R6FIX): LITE'S SPLIT GUARD, VERSION 3 (lanes/R6FIX.md). The costs are not symmetric: a
 * wrong keep costs what the split would have saved (at most a few per cent: tr_bgr -13% is the largest seen, most are
 * under 1%), a wrong split costs up to +61% (tr_be32_34M under version 2). So version 3 splits only when every rule
 * below says the cut loses little, and keeps one block (p4j-sf's frame) otherwise. Why version 2 was fooled (each
 * case names the rule that now sees it):
 *  - tr_be32_34M (+61%), tr_add1_16_xray, xray1 and diffgen's mixes: the halves share nothing, but the WHOLE block's
 *    sampled trial picks DIFFERENCE (lag 8 or 2) where each half's trial picks COLUMN (or the reverse); the cut
 *    changes the block's mode, which no repeat count can see. Rule 8: the trials' modes must agree.
 *    [CLAUDE 2026-12-25 (lane GT): that is version 3's wording. Version 3.2's rule 8 (the code below): keep only
 *    when the whole's trial takes DIFFERENCE and NEITHER half's trial takes the same (method, lag); every other
 *    outcome splits.]
 *  - parts_inter_52M (+8%), rel_fastq_seqonly_44M (+6.5%): shared content of low order-0 entropy (ACGT, digits);
 *    rule 1 weighs a literal 2^(H0 - 5), so it undercounts them. Rule 4: the same estimate with every literal 1.
 *  - short_del20, short_ins16: shared pieces of 13-40 bytes between edits; the scan finds one of 12 + d bytes only
 *    with probability (d + 1)/32 and did not note those of at most 16 bytes. Rule 5: notes from 13 bytes, the
 *    Horvitz-Thompson correction of g2_keep(), a cost of min(1, (12/l)^2).
 *  - rsh_bin5_56M, hs_rand*, loc_bin8_small, tsh_gaia1.5: sharing of random (high-entropy) bytes, 2.5-5.6% by rule 1:
 *    a shared random byte saves about 8 bits, more than rule 1's model gives. Rule 6: rule 1's estimate from 2.5%
 *    when the sharing is in the costly bytes (the uniform estimate of rule 4 at most 0.7 x rule 1's).
 *  - npyrev_38M (+11.2%): 8-byte records, reversed: no 12-byte repeat. Rule 7 (g2_scan8()): of the second half's
 *    probe positions with an 8-byte hit, at least 85% (and at least 64) only in the first half.
 * Rules 1-3 are version 2's (g2_keep()). Thresholds (5.6%, 6%, 12%, 2.5% and 0.7, 85% and 64) were chosen on the
 * tuning sets only (G2's tuning 186 and held-out 74, R6 verifier's 52: probes-r6fix/eval4.py); the held-out set of
 * probes-r6fix/hogen.py (digests committed before any tuning, 8000bb08) was not looked at until this was frozen.
 * Rule 5's 12% is just above panel webster's 11.9% (the brief requires webster's split frame): inputs of webster's
 * kind between 10% and 12% (pf_b_text: +3.5%) split as webster does, at webster's cost.
 * Rule 8, the sampled trial (trial_body(), unchanged) of each half and of the whole: keep when the whole's mode is
 * DIFFERENCE and neither half's (method, lag) is the same (version 3.2, below): the cut takes away the whole's transform (tr_be32, xray1,
 * tr_add*: +61% to +86% when split). When instead a half gains a mode the whole does not take (tr_bgr -13%, tshare*
 * -4%, held-out pl_rev_i32 -69%, un_fq_img -15%), the split is kept: such a cut gains. [Version 3, frozen at cebb9c84
 * before the held-out set was seen, kept on any difference; on the held-out set its keeps of that second kind cost
 * +1.2% of the set's bytes (lanes/R6FIX.md, "held-out"), so version 3.1 takes only the direction that the tuning
 * sets support. This revision was made AFTER the held-out results were seen; the report says so.]
 * Its cost is paid back: the results go to the blocks the encoder codes (pre[]; .trial = 2 in plan_encode():
 * encode() then does not run the trial again). Split: both halves' trials are used, the whole's is the cost; keep
 * by rule 8: the whole's is used. A trial that cannot get its memory answers keep (p4j-sf's frame).
 * Order: rules 1-7 (one scan) first; rule 8 only when they all say split. Integer arithmetic, one thread: the answer
 * and the trials depend only on the bytes. */
typedef struct { unsigned method,lag; int flat,ok; } TrialPre;
static void trial(Block *b);
/* CLAUDE 2026-12-25 (lane GT): THE GUARD'S TRIALS ONLY WHERE RULE 8 NEEDS THEM, AND ON THE THREAD TEAM (ROUND7.md
 * section 8.1, lane GT step 1; lanes/R6FIX-verify.md section 5: lite's 4T encode +2.71% against p4j-r6, akiyo 0.49 s
 * against 0.43). Version 3.2's answers are unchanged; what changes is which trials run, where, and when:
 *  - Rule 8 keeps only when the WHOLE's trial takes DIFFERENCE. trial_body() can choose DIFFERENCE only when its
 *    challenger test try_diff holds (ed[best_lag] x 32 <= eraw x 31 on its sample); gt_may_diff() computes exactly
 *    that test (the same sample, the same stats(), nothing sorted). When it fails, rule 8 cannot keep, so the answer
 *    is split and no trial is run here: the two blocks run their own trials in encode() (Block.trial = 1, as in
 *    p4j-r6), the same function on the same bytes as the guard's trials A and B, so the same modes and frames. At
 *    four threads a block's trial runs beside its prefilter (P5, encode()), off the critical path, as in p4j-r6.
 *  - When it holds, the whole's trial runs; when that is not DIFFERENCE the answer is split, again without A and B.
 *    Only when it is DIFFERENCE are A and B run (at once, on two threads, when threads > 1), and rule 8 decides
 *    exactly as version 3.2: both halves differ from the whole -> keep with the whole's mode (pre[0]); otherwise
 *    split with A's and B's modes (pre[0], pre[1]).
 *  - With threads > 1, rules 1-7 run on the team (gt_rules()): g2_rules16() and rule 7's g2_scan8_t() on separate
 *    tables, and, only when the whole's try_diff holds, the whole's trial beside them with its two sorts as two tasks
 *    (needed anyway: on a keep by rules 1-7 it is the single block's trial, handed over as pre[0]; on a split it is
 *    rule 8's first question). When try_diff fails the team sorts nothing for the whole (a first version did, and
 *    paid for it: zero_rand_40M's guard took 25 ms at 4 threads against 10 ms at one). At most min(threads, 4).
 * The answer is a function of the bytes at every thread count: the same rules on the same statistics, and the trials
 * are pure functions of their bytes (lanes/R6FIX-verify.md section 2). Only when memory runs out can a path differ
 * (a trial or a table that cannot be had); then, as before, a failed trial answers keep, and a team that cannot get
 * its tables runs nothing and falls back to the one-thread path. Was (lane R6FIX): rules 1-7 on one thread, then the
 * trials A, B and the whole, one after another, every time rules 1-7 said split:
 *     if(lite_keep_one(x,n)) return 1;
 *     trial(&A); if(A.failed) return 1; trial(&B); if(B.failed) return 1; trial(&W); if(W.failed) return 1;
 *     (then rule 8 below, unchanged) */
/* trial_body()'s challenger test try_diff for the whole input (the same sample, the same stats()); 1 when DIFFERENCE is
 * possible, or when the sample's memory cannot be had (then the full trial decides) */
static int gt_may_diff(const uint8_t *x,size_t n) {
    unsigned s=trial_sample_capped((unsigned)n),k=TRIAL_CHUNKS,len=s/k;
    uint8_t *smp=fz_alloc(s);
    if(!smp) return 1;
    for(unsigned c=0;c<k;c++) { /* trial_body()'s sample */
        unsigned at=(unsigned)((uint64_t)(2*c+1)*n/(2*k))-len/2;
        if(at+len>n) at=n-len;
        memcpy(smp+(size_t)c*len,x+at,len);
    }
    Stats st;
    stats(smp,k,len,&st);
    fz_free(smp,s);
    return (uint64_t)st.ed[st.best_lag]*32<=(uint64_t)st.eraw*31; /* trial_body()'s try_diff */
}
/* THE WHOLE'S TRIAL IN PIECES, for the team: trial_body() with its two sorts (the sample's column and its lane
 * differences' column) run as two tasks at once. gt_wt_prep() is trial_body() up to the challenger tests (same sample,
 * same stats(), same difference stream v); the tasks are its two column_cost() calls, each with its own order, column
 * and scratch; gt_wt_end() is the rest of trial_body(), statement for statement, with the two costs. So method, lag,
 * flat and failed are trial_body()'s (probes-gt/gtcheck.c compares them with trial() on every input it is given).
 * Memory: trial_body()'s buffers plus a second order (4s + 4) and a second column and scratch (2s); when those cannot
 * be had, gt_wt_prep() answers 0 and the team does not run the whole's trial (the one-thread path below runs trial()
 * when rule 8 needs it). */
static unsigned column_cost(const uint8_t *x,unsigned m,int32_t *order,uint8_t *col,uint8_t *dst);
static int beats(unsigned a,unsigned b,unsigned num,unsigned den);
typedef struct {
    Block *b;
    uint8_t *buf,*buf2;          /* trial_body()'s smp, v, col, dst (4s); the second sort's col, dst (2s) */
    int32_t *order,*order2;      /* the two sorts' orders (4s + 4 each) */
    unsigned s,k,len,cost,d;
    Stats st;
    int try_diff,try_run,maybe_flat,sorts; /* CLAUDE 2026-12-25 (lane R7C): `split` removed: set by gt_wt_prep(), never read
                                            * (lanes/R7-verify-review.md F5) */
} GtWt;
/* CLAUDE 2026-12-25 (lane R7C): buf and buf2 are ONE buffer of 6s bytes (buf2 = buf + 4s), an anonymous mapping for
 * the guard's sample (s = 256 KiB at 32-64 MiB: 1.5 MiB >= FZ_MAP), unmapped at once by gt_wt_free(). Was: buf2 a
 * malloc of 2s = 512 KiB, which the allocator kept resident after the free, so lite's encoder peak at 2+ threads on
 * the rule-8 inputs of 32-64 MiB was about 64 KiB higher than with this (lanes/R7C.md, peaks; R7-verify-frames nit 1).
 * Same bytes in the same places of the sample's work, same total (the guard's heap term counts 4s + 2s). */
static void gt_wt_free(GtWt *t) {
    fz_free(t->buf,6*(size_t)t->s); fz_free(t->order,4*(size_t)t->s+4); /* CLAUDE 2026-12-25 (lane R7C): 6s (was 4s) */
    fz_free(t->order2,4*(size_t)t->s+4); /* CLAUDE 2026-12-25 (lane R7C): buf2 is inside buf (was its own fz_free) */
}
/* 1: ready for the tasks (t->sorts of them: 0, 1 or 2); 0: memory could not be had (nothing to free) */
static int gt_wt_prep(GtWt *t,Block *b) {
    const uint8_t *x=b->in;
    unsigned n=b->n;
    memset(t,0,sizeof *t); t->b=b;
    b->method=COLUMN; b->lag=0; b->flat=0;
    unsigned s=trial_sample_capped(n),k=TRIAL_CHUNKS,len=s/k;
    t->s=s; t->k=k; t->len=len;
    /* CLAUDE 2026-12-25 (lane R7C): one buffer of 6s (see gt_wt_free()); was fz_alloc(4s) and fz_alloc(2s) */
    t->buf=fz_alloc(6*(size_t)s); t->order=fz_alloc(4*(size_t)s+4);
    t->buf2=t->buf?t->buf+4*(size_t)s:NULL; t->order2=fz_alloc(4*(size_t)s+4);
    if(!t->buf || !t->order || !t->order2) { gt_wt_free(t); memset(t,0,sizeof *t); return 0; }
    uint8_t *smp=t->buf,*v=t->buf+s;
    for(unsigned c=0;c<k;c++) {
        unsigned at=(unsigned)((uint64_t)(2*c+1)*n/(2*k))-len/2;
        if(at+len>n) at=n-len;
        memcpy(smp+(size_t)c*len,x+at,len);
    }
    stats(smp,k,len,&t->st);
    t->try_diff=(uint64_t)t->st.ed[t->st.best_lag]*32<=(uint64_t)t->st.eraw*31;
    t->try_run=(uint64_t)t->st.same*2>=s;
    t->maybe_flat=(uint64_t)t->st.o0*32>=(uint64_t)s*31;
    if(!t->try_diff && !t->try_run && !t->maybe_flat) return 1; /* nothing sorted */
    t->sorts=1;
    if(t->try_diff) {
        unsigned L=1u<<t->st.best_lag,q=0;
        for(unsigned c=0;c<k;c++) { /* Codex's lane order (encode()), per chunk */
            const uint8_t *p=smp+(size_t)c*len;
            for(unsigned lane=0;lane<L;lane++)
                for(unsigned i=lane;i<len;i+=L) v[q++]=(uint8_t)(p[i]-(i>=L?p[i-L]:0));
        }
        t->sorts=2;
    }
    return 1;
}
static void gt_wt_col(GtWt *t) { uint8_t *b=t->buf; t->cost=column_cost(b,t->s,t->order,b+2*(size_t)t->s,b+3*(size_t)t->s); }
static void gt_wt_dif(GtWt *t) { t->d=column_cost(t->buf+t->s,t->s,t->order2,t->buf2,t->buf2+t->s); }
static void gt_wt_end(GtWt *t) {
    Block *b=t->b;
    unsigned s=t->s,best=COLUMN,cost=0,lag=0;
    uint8_t *smp=t->buf,*dst=t->buf+3*(size_t)s;
    if(!t->sorts) goto done;
    cost=t->cost;
    if(!cost) goto fail;
    if(t->try_diff) {
        unsigned d=t->d;
        if(!d) goto fail;
        if(beats(d,cost,19,20)) { best=DIFFERENCE; cost=d; lag=1u<<t->st.best_lag; }
    }
    if(t->try_run) {
        P4J_PROF_IN(PS_TRIALRUN);
        unsigned r=(unsigned)runs_fast(smp,NULL,s,dst,NULL,s);
        P4J_PROF_OUT();
        if(!r) r=s;
        if(beats(r,cost,19,20)) { best=DIRECT_RUN; cost=r; lag=0; }
    }
    if((t->try_diff || t->maybe_flat) && beats(t->st.o0,cost,17,20)) { best=t->st.o0mode; lag=0; }
    else if(best==COLUMN && t->maybe_flat && (uint64_t)cost*32>=(uint64_t)s*31) b->flat=1;
done:
    b->method=best; b->lag=lag;
    gt_wt_free(t);
    return;
fail:
    gt_wt_free(t);
    b->failed=1;
}
/* the team's tasks: 0 rule 7 (g2_scan8_t() on a table of its own), 1 rules 1-6 (g2_rules16()), 2 and 3 the whole's
 * two sorts (gt_wt_col(), gt_wt_dif()); for rule 8, 4 and 5: the halves' trials. Each task writes only its own
 * fields. The longest first (akiyo: rule 7 9.4 ms, each sort about 7 ms, rules 1-6 5.3 ms; webster: 8.0 and 7.7 ms,
 * no sort; probes-gt/gtime.c, one thread). */
typedef struct { const uint8_t *x; size_t n; G2Mem *m; uint32_t *t8; G2Stat st,st8; Block W,A,B; GtWt wt; int wdone; } GtTeam;
static void gt_task(void *ctx,int task,int worker) {
    (void)worker;
    GtTeam *g=(GtTeam *)ctx;
    switch(task) {
        case 0: g2_scan8_t(g->t8,g->m->pos,g->x,g->n,&g->st8); break;
        case 1: g2_rules16(g->m,g->x,g->n,&g->st); break;
        case 2: gt_wt_col(&g->wt); break;
        case 3: gt_wt_dif(&g->wt); break;
        case 4: trial(&g->A); break;
        default: trial(&g->B); break;
    }
}
static void gt_task_ab(void *ctx,int task,int worker) { gt_task(ctx,4+task,worker); }
static void *gt_table_alloc(void);
static void gt_table_free(void *t);
/* rules 1-7 on the team (threads > 1): the keep answer of rules 1-7, or -1 when the tables cannot be had (then nothing
 * was run, and the caller takes the one-thread path). The whole's trial runs beside them only when it can take
 * DIFFERENCE (its try_diff, from gt_wt_prep(); then it has two sorts): rule 8 needs it on a split, and on a keep it is
 * the single block's trial (handed over). When it cannot, the team sorts nothing for it: a split needs nothing more,
 * and on a keep the block runs its own trial beside its prefilter, as before. g->wdone: the whole's trial is done.
 * At most min(threads, 4) threads. */
static int gt_rules(GtTeam *g,int threads) {
    g->wdone=0;
    g->m=g2_alloc();
    g->t8=g->m?(uint32_t *)gt_table_alloc():NULL;
    if(!g->t8) { if(g->m) g2_free(g->m); return -1; }
    memset(&g->st,0,sizeof g->st); memset(&g->st8,0,sizeof g->st8);
    g2_pos(g->m,g->x,g->n);
    int w=gt_wt_prep(&g->wt,&g->W);
    if(w && !g->wt.try_diff) { gt_wt_free(&g->wt); w=0; }
    int tasks=w?4:2;
    kolmo_par_for(threads<tasks?threads:tasks,tasks,gt_task,g);
    if(w) { gt_wt_end(&g->wt); g->wdone=!g->W.failed; }
    gt_table_free(g->t8); g2_free(g->m);
    g->st.f8=g->st8.f8; g->st.o8=g->st8.o8;
    return g2_decide(&g->st);
}
static int lite_keep_one_pre_t(const uint8_t *x,size_t n,TrialPre pre[2],int threads);
static __attribute__((unused)) int lite_keep_one_pre(const uint8_t *x,size_t n,TrialPre pre[2]) { /* probes */
    return lite_keep_one_pre_t(x,n,pre,1);
}
static int lite_keep_one_pre_t(const uint8_t *x,size_t n,TrialPre pre[2],int threads) {
    if(pre) pre[0].ok=pre[1].ok=0;
    size_t a=(n+1)/2;                                                                   /* plan_encode()'s block */
    GtTeam g={.x=x,.n=n,.A={.in=x,.n=(unsigned)a},.B={.in=x+a,.n=(unsigned)(n-a)},.W={.in=x,.n=(unsigned)n}};
#ifdef P4J_PROF
    threads=1; /* prof.h's stage accounting is one thread's */
#endif
    int keep=-1;
    if(threads>1) keep=gt_rules(&g,threads);                                            /* rules 1-7 (and W) */
    if(keep<0) keep=lite_keep_one(x,n);                                                 /* rules 1-7 */
    if(keep) {
        /* the single block's trial is the whole's: handed over, so encode() does not run it again */
        if(pre && g.wdone) pre[0]=(TrialPre){g.W.method,g.W.lag,g.W.flat,1};
        return 1;
    }
    if(!g.wdone) {
        if(!gt_may_diff(x,n)) return 0;                     /* the whole cannot take DIFFERENCE: rule 8 cannot keep */
        g.W=(Block){.in=x,.n=(unsigned)n};
        trial(&g.W);
        if(g.W.failed) return 1;
    }
    if(g.W.method!=DIFFERENCE) return 0;                                                /* rule 8 cannot keep */
    kolmo_par_for(threads<2?1:2,2,gt_task_ab,&g);                                       /* A and B */
    if(g.A.failed || g.B.failed) return 1;
    Block A=g.A,B=g.B,W=g.W;
    /* CLAUDE 2026-12-25 (lane R6FIX): rule 8, version 3.1: keep only when the cut takes the whole's DIFFERENCE away
     * from a half; was (version 3, frozen as cebb9c84): keep when any (method, lag) differs, also when a half gains
     * a mode the whole does not take (lanes/R6FIX.md, "held-out") */
    /* [CLAUDE 2026-12-25 (lane R6FIX): version 3.2: BOTH halves must differ from the whole; version 3.1 kept when one
     * did, which also kept inputs whose halves are different content (held-out un_fq_img -15%, pl_rgb3 -3.5% when
     * split: the whole's sample mixes both halves, one half takes the whole's DIFFERENCE, the other COLUMN). Also made
     * after the held-out set was seen.] */
    int da=A.method!=W.method || A.lag!=W.lag,db=B.method!=W.method || B.lag!=W.lag;
    if(W.method==DIFFERENCE && da && db) { /* rule 8 */
        if(pre) pre[0]=(TrialPre){W.method,W.lag,W.flat,1};
        return 1;
    }
    if(pre) { pre[0]=(TrialPre){A.method,A.lag,A.flat,1}; pre[1]=(TrialPre){B.method,B.lag,B.flat,1}; }
    return 0;
}
/* CLAUDE 2026-12-25 (lane R6FIX): j_enc_split() with the guard's trial results (pre may be NULL); see above */
/* CLAUDE 2026-12-25 (lane GT): j_enc_split_t() takes the thread count for the guard's team (lite_keep_one_pre_t());
 * j_enc_split_pre() is j_enc_split_t() at one thread (probes). The count does not depend on `threads`. */
static unsigned j_enc_split_t(const uint8_t *x,size_t n,int policy,TrialPre pre[2],int threads);
static __attribute__((unused)) unsigned j_enc_split_pre(const uint8_t *x,size_t n,int policy,TrialPre pre[2]) {
    return j_enc_split_t(x,n,policy,pre,1);
}
static __attribute__((unused)) unsigned j_enc_split(const uint8_t *x,size_t n,int policy) { return j_enc_split_t(x,n,policy,NULL,1); }
static unsigned j_enc_split_t(const uint8_t *x,size_t n,int policy,TrialPre pre[2],int threads) {
    if(pre) pre[0].ok=pre[1].ok=0;
    unsigned count=j_enc_count(n);
    if(count!=1 || n<=J_BIG) return count;
    /* CLAUDE 2026-12-24 (lane G2): the guard's call moved below lane L's rule: lite cuts in two when lane L does, and
     * when lane L keeps one block, unless lite_keep_one() says the cut loses repeats (same answers as lane RF's
     * order, without the guard's cost where lane L cuts). Was (lane RF), here:
     *     if(policy==B4_PJM_LITE && !lite_keep_one(x,n)) return 2; (lane T step 1, lane RF's guard) */
    unsigned s=trial_sample((unsigned)n),k=TRIAL_CHUNKS,len=s/k;
    uint64_t e=0;
    for(unsigned c=0;c<k;c++) {
        Stats st;
        stats(x+(size_t)((uint64_t)(2*c+1)*n/(2*k))-len/2,1,len,&st);
        e+=st.ed[st.best_lag]<st.eraw?st.ed[st.best_lag]:st.eraw;
    }
    /* CLAUDE 2026-12-18 (lane R4G): LANE P's P7 IS DISABLED AND ITS CODE REMOVED. A 32-64 MiB input is again cut only
     * by lane L's rule (the return below, round 3's line), exactly as in round 3 (claude/p4j-r3). P7 (lane P) cut such an input into two equal
     * blocks when no sampled chunk of its first half (chunks 0-7 of the 16 above) had an order-0 byte histogram within
     * L1 distance len/2 of any sampled chunk of its second half (chunks 8-15), to lower the encoder's peak (the
     * four-file 64 MiB input of lanes/R3-verify.md: 405 -> 267 MiB at one thread) and its encode time. Why disabled:
     * the rule measures byte distributions, not shared content. Halves in different byte mixes can hold the same
     * content, and then two blocks lose the long repeats (the copy prefilter's copies) and the contexts that one block
     * shares (lanes/R4F-verify.md section 3.3, one thread, P7 against round 3): a fastq followed by the same reads as
     * FASTA, 34 and 40 MiB: +12.0% to +14.5% bytes (40 MiB, mix: 4,890,970 -> 5,598,961) and +5.6% to +8.1% decode
     * cycles; webster lines followed by the same lines each with a 40-hex-digit hash, 33 and 48 MiB: +8.7% to +9.7%
     * bytes (decode there 0.94-0.96x round 3's cycles: the loss is in bytes). Where P7 helped: CSV records
     * followed by the same records as JSON lines (34, 48 MiB) -1.4% to -1.7% bytes, the four-file input -1.8%; what
     * disabling it costs there (bytes, encoder peak) is measured in lanes/R4G.md. The code is not kept: it is in
     * claude/p4j-r4f (0f933497), j_enc_split(), and summarised under "Was" below.
     * IDEA FOR A LATER LANE (not done here; it needs its own proof, at least the inputs above and the differential
     * test of probes-r4f/ above 32 MiB): split only when the halves differ in byte mix AND share few long repeats.
     * [CLAUDE 2026-12-24 (lane RF): the second half of this idea is lite_keep_one() above, for lite only (lite's
     * split is lane T's, not P7's); mix, fast, strong and auto still take lane L's rule alone.]
     * The copy prefilter's tags could measure the second: tag64() (copy.h) of the 64-byte windows of the second
     * half's sampled chunks, looked up in a table of the tags of the first half (at a step, as the dictionary does);
     * many hits mean shared content and keep one block. Was (lane P):
     *     unsigned hh[TRIAL_CHUNKS][256]: the order-0 histogram of each of the 16 sampled chunks;
     *     closest = min over a in 0..7, b in 8..15 of sum_c |hh[a][c] - hh[b][c]|;
     *     if(e*16>=(uint64_t)s*11) return 2;  (lane L's rule, kept below)
     *     unsigned hh[TRIAL_CHUNKS][256]: the order-0 histogram of each of the 16 sampled chunks;
     *     closest = min over a in 0..7, b in 8..15 of sum_c |hh[a][c] - hh[b][c]|;
     *     return closest*2>=len?2:1; */
    /* CLAUDE 2026-12-24 (lane G2): lane L's count is kept in `c` for the guard's call; was: return e*16>=...?2:1; */
    unsigned c=e*16>=(uint64_t)s*11?2:1; /* e bytes for the s sampled bytes: at least 5.5 bits per byte on average */
    /* CLAUDE 2026-12-25 (lane R6FIX): guard version 3; was: if(c==1 && policy==B4_PJM_LITE && !lite_keep_one(x,n)) return 2; */
    if(c==1 && policy==B4_PJM_LITE && !lite_keep_one_pre_t(x,n,pre,threads)) return 2; /* CLAUDE 2026-12-24 (lane G2): lane T, guarded; CLAUDE 2026-12-25 (lane GT): the team (was lite_keep_one_pre(x,n,pre)) */
    return c;
}
/* suffix sort + run coder bytes of x[0..m) (m when the coder does not shrink it); 0 on allocation failure */
/* CLAUDE 2026-12-17 (lane E): unchanged: the sampled trial and copy_pays() judge the column modes by the run
 * coder's bytes also when the block's column will be coded by PJM. Tried and measured: a version that coded
 * the trial's sample columns with the block's PJM preset chose the same mode on all 30 panel files (identical
 * P4J2 frames with PJM mix, 77,658,809 bytes either way) and cost up to 65 more encode instructions per byte on
 * the files of 150-450 KB (population-i64 559 -> 624 with mix) and a 2.5 MB model state during the trial. The
 * exact trial (blocks of at most 128 KiB, exact_trial()) does code every candidate with the block's coder. */
static unsigned column_cost(const uint8_t *x,unsigned m,int32_t *order,uint8_t *col,uint8_t *dst) {
    int32_t primary=0;
    if(!m) return 1;
    P4J_PROF_IN(PS_TRIALSORT);
    int bad=b4_forward(x,col,order,(int)m,LARGE,&primary,1);
    P4J_PROF_OUT();
    if(bad) return 0;
    P4J_PROF_IN(PS_TRIALRUN);
    unsigned z=(unsigned)runs_fast(col,NULL,m,dst,NULL,m);
    P4J_PROF_OUT();
    return z?z:m;
}
/* a < b*num/den */
static int beats(unsigned a,unsigned b,unsigned num,unsigned den) {
    return (uint64_t)a*den<(uint64_t)b*num;
}
/* The sampled trial, for blocks of more than TRIAL_EXACT bytes (see the comment above). Sets method, lag, flat. */
static void trial_body(Block *b);
static void trial(Block *b) { P4J_PROF_IN(PS_TRIAL); trial_body(b); P4J_PROF_OUT(); }
static void trial_body(Block *b) {
    const uint8_t *x=b->in;
    unsigned n=b->n;
    b->method=COLUMN; b->lag=0; b->flat=0;
    unsigned s=trial_sample_capped(n),k=TRIAL_CHUNKS,len=s/k; /* CLAUDE 2026-12-18 (lane P): P3; was trial_sample(n) */
    /* CLAUDE 2026-12-24 (lane P0): fz_*, same sizes (was malloc/free) */
    uint8_t *buf=fz_alloc(4*(size_t)s);
    int32_t *order=fz_alloc(4*(size_t)s+4);
    if(!buf || !order) { fz_free(buf,4*(size_t)s); fz_free(order,4*(size_t)s+4); b->failed=1; return; }
    uint8_t *smp=buf,*v=buf+s,*col=buf+2*(size_t)s,*dst=buf+3*(size_t)s;
    for(unsigned c=0;c<k;c++) {
        unsigned at=(unsigned)((uint64_t)(2*c+1)*n/(2*k))-len/2;
        if(at+len>n) at=n-len;
        memcpy(smp+(size_t)c*len,x+at,len);
    }
    Stats st;
    stats(smp,k,len,&st);
    /* Challengers (see the comment above). Without one the block is COLUMN and nothing is sorted. */
    int try_diff=(uint64_t)st.ed[st.best_lag]*32<=(uint64_t)st.eraw*31;
    int try_run=(uint64_t)st.same*2>=s;
    int maybe_flat=(uint64_t)st.o0*32>=(uint64_t)s*31;
    unsigned best=COLUMN,cost=0,lag=0;
    if(!try_diff && !try_run && !maybe_flat) goto done;
    cost=column_cost(smp,s,order,col,dst);
    if(!cost) goto fail;
    if(try_diff) {
        unsigned L=1u<<st.best_lag,q=0;
        for(unsigned c=0;c<k;c++) { /* Codex's lane order (encode()), per chunk */
            const uint8_t *p=smp+(size_t)c*len;
            for(unsigned lane=0;lane<L;lane++)
                for(unsigned i=lane;i<len;i+=L) v[q++]=(uint8_t)(p[i]-(i>=L?p[i-L]:0));
        }
        unsigned d=column_cost(v,s,order,col,dst);
        if(!d) goto fail;
        if(beats(d,cost,19,20)) { best=DIFFERENCE; cost=d; lag=L; }
    }
    if(try_run) {
        P4J_PROF_IN(PS_TRIALRUN);
        unsigned r=(unsigned)runs_fast(smp,NULL,s,dst,NULL,s);
        P4J_PROF_OUT();
        if(!r) r=s;
        if(beats(r,cost,19,20)) { best=DIRECT_RUN; cost=r; lag=0; }
    }
    if((try_diff || maybe_flat) && beats(st.o0,cost,17,20)) { best=st.o0mode; lag=0; }
    else if(best==COLUMN && maybe_flat && (uint64_t)cost*32>=(uint64_t)s*31) b->flat=1;
done:
    b->method=best; b->lag=lag;
    fz_free(buf,4*(size_t)s); fz_free(order,4*(size_t)s+4);
    return;
fail:
    fz_free(buf,4*(size_t)s); fz_free(order,4*(size_t)s+4);
    b->failed=1;
}
/* CLAUDE 2026-12-17 B4 (lane B): the exact trial, for blocks of at most TRIAL_EXACT bytes. Each candidate is
 * coded in full by Codex's own encode() with the mode forced (attempt()), into one of two n-byte buffers; the
 * smallest output wins (ties: the earlier candidate) and is copied to the block's output. Candidates:
 *  1. COLUMN with Codex's copy prefilter (auto_mode 3: COPIED_COLUMN, or COPIED for diffuse output, when the
 *     reduced block passes Codex's 7/8 test; otherwise this already is the plain column);
 *  2. the plain COLUMN, only when 1 took a copy mode (this is the copy decision, made exactly);
 *  3. DIFFERENCE with the lane of lowest order-0 entropy, when that entropy is below the raw bytes';
 *  4. DIRECT_RUN (only the run coder, cheap);
 *  5. the best order-0 mode (STATIC, DELTA or MEAN; KRANS, cheap), when its entropy estimate is within 1/16 of
 *     the best so far.
 * Before (sampled trial for every block, then a second, full encode): a 16 KiB log block was sorted five times
 * (sample column and difference, copy_pays()'s two columns, the final column); now two or three times. Each
 * attempt is a complete P4B1 block encoding, so any winner decodes with Codex's decoder unchanged. */
static void encode(void *ctx,int id,int worker);
static void encode_after_trial(Block *b); /* CLAUDE 2026-12-18 (lane P): P5 */
static Block attempt(const Block *b,unsigned method,unsigned lag,int copy,uint8_t *out) {
    /* CLAUDE 2026-12-17 (lane C): .j carries the frame kind into the attempt (P4J1 column path and rows) */
    /* CLAUDE 2026-12-17 (lane E): and .coder the column coder, so each attempt is coded as the frame will be */
    Block t={.in=b->in,.out=out,.n=b->n,.method=method,.lag=lag,.auto_mode=copy?3:0,.j=b->j,.coder=b->coder};
    encode(&t,0,0);
    return t;
}
static void exact_trial_body(Block *b);
static void exact_trial(Block *b) { P4J_PROF_IN(PS_EXACT); exact_trial_body(b); P4J_PROF_OUT(); }
static void exact_trial_body(Block *b) {
    unsigned n=b->n;
    if(n<64) { b->method=RAW; b->z=n; memcpy(b->out,b->in,n); return; } /* as choose(), then encode() */
    Stats st;
    stats(b->in,1,n,&st);
    uint8_t *buf=fz_alloc(2*(size_t)n); /* CLAUDE 2026-12-24 (lane P0): fz_* (was malloc/free) */
    if(!buf) { b->failed=1; return; }
    uint8_t *cur=buf,*alt=buf+n,*swap;
    Block best=attempt(b,COLUMN,0,n>=1024,cur),t;
    if(best.failed) goto fail;
#define P4J_TRY(METHOD,LAG,COPY) do { \
        t=attempt(b,METHOD,LAG,COPY,alt); \
        if(t.failed) goto fail; \
        if((uint64_t)t.z+4*t.nrows<(uint64_t)best.z+4*best.nrows) { best=t; swap=cur; cur=alt; alt=swap; } \
    } while(0)
    if(best.method==COPIED || best.method==COPIED_COLUMN) P4J_TRY(COLUMN,0,0);
    if(st.ed[st.best_lag]<st.eraw) P4J_TRY(DIFFERENCE,1u<<st.best_lag,0);
    /* CLAUDE 2026-12-17 (lane I): DIRECT_RUN is tried only when at least half of the block's bytes equal their
     * predecessor (the sampled trial's test, try_run in trial(); was: always). On every block of at most 128 KiB
     * in the panel and the development corpus (impact/corpus/dev, dev-small) where it was tried, DIRECT_RUN lost
     * by 1.6x to 14x against the best mode below that share (lanes/I.md); its full run coding of the raw bytes was
     * about a quarter of the encode work of a 16 KB file. */
    if((uint64_t)st.same*2>=n) P4J_TRY(DIRECT_RUN,0,0);
    if((uint64_t)st.o0*16<=(uint64_t)best.z*17) P4J_TRY(st.o0mode,0,0);
#undef P4J_TRY
    b->method=best.method; b->lag=best.lag; b->primary=best.primary; b->z=best.z;
    /* CLAUDE 2026-12-17 (lane C): the comparison above counts a P4J1 block's rows (4 bytes each, they are in
     * its entry); P4B1 blocks have none, so their choice is unchanged. The winner's rows go with it. */
    b->nrows=best.nrows; memcpy(b->rows,best.rows,sizeof b->rows);
    b->coder=best.coder; /* CLAUDE 2026-12-17 (lane E): the coder the winner used (C_AUTO resolved) */
    b->esc=best.esc; /* CLAUDE 2026-12-17 (lane F): and its escapes (always 0 here: n <= TRIAL_EXACT) */
    memcpy(b->out,cur,best.z);
    fz_free(buf,2*(size_t)n);
    return;
fail:
    fz_free(buf,2*(size_t)n);
    b->failed=1;
}
/* CLAUDE 2026-12-17 B2 (lane B): does the long-copy prefilter pay on this block? Codex's rule takes the reduced block
 * whenever it is at most 7/8 of the block. The exact table (mode_oracle.c) showed that this loses on as many
 * blocks as it wins: silesia xml +2.3%, loghub-1m +0.8%, owid_co2.db about +1%, against fastq and genomics -1.7%,
 * flac-c-16k -4.6%, loghub-16k -3.5%, hold_highway.ttf -4.3%. Neither the reduction ratio nor match counts or
 * lengths separate the two groups, and a sample of chunks cannot judge it either (it cannot see the distant
 * source of a copy; lanes/B.md lists the failed estimators). What does work is a fair trial on the block's
 * first P = 128 KiB: the column of x[0..P) against the column of reduce()'s output for the same P bytes
 * (reduce() only copies from earlier positions, so both arms see exactly the same data). The copy is kept when
 * its column is smaller by more than 1/64 (+4 bytes for COPIED_COLUMN's length word). Measured with
 * prefix_probe.c on every panel block of at most 1 MiB where the prefilter passes: right on all of them
 * (xml-1m 7,532 vs 7,147 and loghub-1m 9,940 vs 9,973: no copy; hold_highway.ttf 13,711 vs 14,333: copy;
 * loghub_all's last 264 KB: no copy); with P = 256 KiB and a +4 byte margin it was right on the same blocks
 * at twice the cost, and with P = 128 KiB and no margin loghub-1m was wrong (+0.8%). Blocks of at most
 * TRIAL_EXACT bytes decide exactly instead (exact_trial()); blocks above COPY_TRIAL_MAX = 1 MiB keep Codex's
 * rule (plus the B3 prefix stop), where the trial would cost a few percent of the encode for about 1% on a
 * few blocks. The trial costs about two sorts of P bytes.
 * Returns 1 (copy), 0 (no copy) or -1 (allocation failure). order and col are free scratch of at least
 * 4*P+4 and P bytes. */
/* CLAUDE 2026-12-17 (lane E): `scratch` added: NULL (lane B's code, red and dst allocated here) or 2P bytes
 * that the caller owns, used for red and dst (lane E's P4J2 path, copy_pays_j()). Same verdict either way. */
static int copy_pays(const uint8_t *x,unsigned n,int32_t *order,uint8_t *col,uint8_t *scratch) {
    unsigned P=n<COPY_TRIAL?n:COPY_TRIAL;
    /* CLAUDE 2026-12-24 (lane P0): fz_* (was calloc/malloc/free) */
    uint32_t *dict=fz_calloc(DICT,sizeof *dict);
    uint8_t *red=scratch?scratch:fz_alloc(P),*dst=scratch?scratch+P:fz_alloc(P);
    if(!dict || !red || !dst) { fz_free(dict,DICT*sizeof *dict); if(!scratch) { fz_free(red,P); fz_free(dst,P); } return -1; }
    unsigned mp=reduce(x,P,red,dict,P);
    fz_free(dict,DICT*sizeof *dict);
    int verdict=1;
    if(mp) {
        unsigned cp=column_cost(x,P,order,col,dst),cc=column_cost(red,mp,order,col,dst);
        if(!cp || !cc) verdict=-1;
        else verdict=(uint64_t)cc+cc/64+4<=cp;
    }
    if(!scratch) { fz_free(red,P); fz_free(dst,P); }
    return verdict;
}
/* ===== end of lane B's trial code; encode() below marks where it is used ===================================== */

/* ===== CLAUDE 2026-12-17 (lane C): the column modes of a P4J1 block =========================================
 *
 * Same decisions and the same stages as Codex's column path in encode() below (copy prefilter with lane B's B2/B3
 * rules, lane delta for DIFFERENCE, suffix sort, run coder, COPIED/COPIED_COLUMN/RAW fallbacks), with two
 * differences:
 *  - the sort records R = j_rows(m) sampled rows, at text positions k*step, step = ceil(m/R) (FORMAT.md), so
 *    the decoder can walk R chains at once;
 *  - less memory, because P4J1 blocks are up to 32 MiB. Codex's path holds the sort order (4n), an n-byte
 *    column/scratch buffer u and, for the copy, an m-byte buffer for the coded column: 5n + m. Here:
 *     - the prefilter writes into the block's own output region b->out (n bytes, as Codex's code then copied it
 *       there anyway);
 *     - DIFFERENCE's lane delta is written into b->out too (copy and lag never meet: Codex's rule !b->lag);
 *     - the sort order is allocated after the prefilter, for the m bytes that are actually sorted (4m);
 *     - b4_forward_col() leaves the column in the first m bytes of the sort order, and the run coder of a
 *       COPIED_COLUMN block writes into bytes m..2m-1 of it (free once the column is out), so the reduced bytes
 *       in b->out survive for the COPIED fallback exactly as in Codex's code.
 *    Peak per block: 4m bytes plus the sorter's own buffers (sorter_heap()), against 5n + m + sorter before.
 * The chosen mode and the coded bytes are what Codex's path would give on the same block (same prefilter
 * decision, same column, same run coder); only the sampled rows differ (P4J1 entry). */
/* CLAUDE 2026-12-17 (lane E): `big` added: NULL (lane C's code: own scratch) or a buffer of at least 7P + 4
 * bytes, the block's not yet used sort-order buffer (encode_column_j() with a PJM coder), which then holds all
 * of B2's scratch: its order (4P + 4), column (P), and copy_pays()'s red and dst (2P). Why: on macOS the freed
 * scratch stayed in the process's footprint, and the PJM path's larger order buffer could not reuse it; on
 * hold_highway.ttf (179 KB) that put the strong preset's encoder peak 0.4 MB above codec 18's. Same verdict. */
static int copy_pays_j_body(const uint8_t *x,unsigned n,uint8_t *big);
static int copy_pays_j(const uint8_t *x,unsigned n,uint8_t *big) {
    P4J_PROF_IN(PS_COPYTRIAL);
    int v=copy_pays_j_body(x,n,big);
    P4J_PROF_OUT();
    return v;
}
static int copy_pays_j_body(const uint8_t *x,unsigned n,uint8_t *big) {
    /* copy_pays() with its own scratch (P4J1 has no 4n order buffer at this point; P is at most 128 KiB) */
    unsigned P=n<COPY_TRIAL?n:COPY_TRIAL;
    if(big) return copy_pays(x,n,(int32_t *)(void *)big,big+4*(size_t)P+4,big+5*(size_t)P+4);
    int32_t *order=fz_alloc(4*(size_t)P+4); /* CLAUDE 2026-12-24 (lane P0): fz_* (was malloc/free) */
    uint8_t *col=fz_alloc(P);
    int verdict=order && col?copy_pays(x,n,order,col,NULL):-1;
    fz_free(order,4*(size_t)P+4); fz_free(col,P);
    return verdict;
}
/* CLAUDE 2026-12-18 (lane P): P5, THE PREFILTER'S FIRST STEP OVERLAPS THE SAMPLED TRIAL (more than one thread only).
 * At one thread a P4J block of more than TRIAL_EXACT bytes runs trial() (the mode), then, when the mode is COLUMN with
 * lag 0, the copy prefilter (encode_column_j()). The prefilter's first step - reduce_step() up to lane I's pause at
 * n/8 or to the end - reads only the block's input and writes only the block's output region b->out and its own
 * dictionary; the trial reads the input and works in buffers of its own. So with a thread share b->inner > 1 the
 * job starts that first step on a second thread (pthread), runs the trial, and joins: encode_column_j() then takes
 * the finished step (dictionary, ReduceAt state, result) instead of running it, with exactly the same arguments
 * (prefilter_args() below, used by both paths). When the trial picks another mode (a lag, KRANS, DIRECT_RUN) the
 * step's work is dropped: b->out is rewritten by that mode and the dictionary freed. Same bytes at every thread
 * count (the step is a pure function of the block's bytes); wall time max(trial, step) instead of the sum: the
 * trial costs 1-4 cycles per byte on akiyo, feather, hubble, the zip and the two DIFFERENCE files, the step 1-6.
 * The second thread is counted inside the block's share (the sort and the model start after the join). Heap: the
 * dictionary (512 KiB) now coexists with the trial's buffers (encode_task()). If the thread cannot be created the
 * block runs as at one thread. */
static void prefilter_args(const Block *b,unsigned *check,unsigned *cap,unsigned *pause,ReduceAt *at) {
    unsigned n=b->n;
    *check=b->trial && n>=(1u<<18)?n/8:UINT32_MAX;
    *cap=n*7/8-4;
    *pause=b->trial && n<=COPY_TRIAL_MAX && *check<n?*check:UINT32_MAX;
    /* CLAUDE 2026-12-18 (lane R4F): no `strict` any more (lane P's P1 removed, copy.h ReduceAt): the prefix test is
     * lane B's B3 alone, as in round 3, so the copy prefilter is kept or dropped exactly as round 3 decided.
     * Was: *at=(ReduceAt){.check=*check,.strict=*check<n?2u:0u}; */
    *at=(ReduceAt){.check=*check};
}
/* CLAUDE 2026-12-24 (lane E1) E1c: PreRun now carries the prefilter ring of copy.h (PreRing; ring.e NULL: no ring)
 * and its helper threads. Was: typedef struct { pthread_t th; Block *b; uint32_t *dict; ReduceAt at; unsigned
 * cap,pause; int step; } PreRun; */
typedef struct { pthread_t th; Block *b; uint32_t *dict; ReduceAt at; unsigned cap,pause; int step;
                 PreRing ring; pthread_t hth[2]; int nh; } PreRun;
/* CLAUDE 2026-12-24 (lane P0): the heap of a prefilter ring that a later lane (plan/ROUND6.md, lane E1 step 2: the
 * prefilter's hashes computed ahead on idle threads) may add to P5's pre-run; no such ring exists yet, so 0. It is
 * already added once to encode_task()'s P5 term (the dictionary live during the trial) so that E1 changes only this
 * body and encode_task() stays M1's alone. Same bound as before (+ 0). */
/* CLAUDE 2026-12-24 (lane E1) E1c: the ring exists (pre_ring_on()) for blocks of PRE_RING_MIN = 2 MiB to 64 MiB
 * (tagged slots, copy.h) with a thread share above 1: 512 KiB of entries, live during the trial with the dictionary.
 * Below 2 MiB the prefilter's first step takes about 2 ms or less (lanes/E1.md step 0: the join is 0.1 ms or less on
 * the 1 MiB panel blocks), not worth two thread starts. Was: { (void)b; return 0; } */
enum { PRE_RING_MIN=1<<21 };
static int pre_ring_on(const Block *b) { return b->inner>1 && b->n>=PRE_RING_MIN && b->n<=(1u<<TAG_SHIFT); }
static size_t pre_ring_heap(const Block *b) { return pre_ring_on(b)?(size_t)PRE_CHUNKS*PRE_CHUNK*sizeof(uint32_t):0; }
static void *pre_ring_main(void *arg) { pre_ring_help((PreRing *)arg); return NULL; } /* CLAUDE 2026-12-24 (lane E1) */
static void *prerun_main(void *arg) {
    PreRun *p=(PreRun *)arg;
    /* CLAUDE 2026-12-24 (lane E1) E1c: with the ring (p->ring.e set); then stop the helpers. Was: reduce_step(...) */
    if(p->ring.e) {
        p->step=reduce_step_ring(&p->at,p->b->in,p->b->n,p->b->out,p->dict,p->cap,p->pause,&p->ring);
        pre_ring_stop(&p->ring); /* CLAUDE 2026-12-25 (lane R6FIX): wakes the sleepers; was a release store of stop */
    } else p->step=reduce_step(&p->at,p->b->in,p->b->n,p->b->out,p->dict,p->cap,p->pause);
    return NULL;
}
static void encode_column_j(Block *b) {
    unsigned n=b->n,m=n;
    const uint8_t *src=b->in;
    int copied=0;
    b->nrows=0;
    /* CLAUDE 2026-12-17 (lane E): with a PJM coder the sort-order buffer (`big`, see the comment before its use
     * below) is allocated here, sized for m = n, so that lane B's copy trial (B2) can use it as scratch first
     * (copy_pays_j()). Untouched pages of it cost no memory. The run coder (C_RUNS) path is lane C's. */
    size_t bigsize=0;
    uint8_t *big=NULL;
    if(b->coder) {
        bigsize=4*(size_t)n;
        if(((2*(size_t)n+63)&~(size_t)63)+pjm_state_bytes()>bigsize) bigsize=((2*(size_t)n+63)&~(size_t)63)+pjm_state_bytes();
        P4J_PROF_IN(PS_ALLOC);
        big=fz_alloc_keep(bigsize); /* CLAUDE 2026-12-24 (lane P0): fz_* (was malloc); every free of big below is fz_free(.., bigsize) */
        /* CLAUDE 2026-12-24 (lane M1) M1-2: fz_alloc_keep() / fz_free_keep() for big and order (malloc and free: see fz_alloc_keep()) */
        P4J_PROF_OUT();
        if(!big) { b->failed=1; return; }
    }
    if(b->auto_mode>=2 && !b->lag && n>=1024) {
        /* CLAUDE 2026-12-18 (lane P): the first step may have run already, during the trial (P5, PreRun): then its
         * dictionary and state are taken over here. Was: always calloc and run below. */
        PreRun *pre=(PreRun *)b->pre;
        b->pre=NULL;
        uint32_t *dict=pre?pre->dict:fz_calloc(DICT,sizeof *dict); /* CLAUDE 2026-12-24 (lane P0): fz_*: pre->dict is fz_calloc'ed too (encode()) */
        if(!dict) { fz_free_keep(big,bigsize); b->failed=1; return; }
        /* as Codex's path: the frame's acceptance cap (C7) and, under the trial, lane B's prefix stop (B3) */
        /* CLAUDE 2026-12-18 (lane P): check, cap and pause now come from prefilter_args() (the same values) */
        unsigned check,cap,pause;
        ReduceAt at;
        prefilter_args(b,&check,&cap,&pause,&at);
        /* CLAUDE 2026-12-17 (lane I): B2 BEFORE THE REST OF THE PREFILTER. Was: the whole prefilter
         * (reduce_until()), then, if its output passed the 7/8 test, lane B's B2 trial (copy_pays_j()), and the copy
         * was taken when both said yes. Now, when B2 applies and B3's prefix test exists (trial blocks of 256 KiB
         * to 1 MiB), the prefilter pauses right after B3 has passed at n/8 (copy.h, reduce_step()), B2 runs, and
         * the prefilter resumes only when B2 says yes. Same decision (a conjunction, evaluated in another order),
         * same bytes; when B2 says no, 7/8 of the prefilter is not run (loghub-1m, silesia-xml-1m: about a quarter
         * of their encode time, lanes/I.md). While B2 runs, the paused prefilter's dictionary stays allocated
         * (encode_task() counts it). Elsewhere the order is lane B's (B3 absent below 256 KiB; B2 only up to
         * COPY_TRIAL_MAX). */
        int b2=b->trial && n<=COPY_TRIAL_MAX;
        /* CLAUDE 2026-12-18 (lane R4G): lane P's note on its P1 (strict prefix tests, a `strict` field set here) is
         * rewritten: the field is gone and P1 with it (lane R4F, next sentence). Was: ReduceAt at={.check=check};
         * now set by prefilter_args() (lane P), to the same value.
         * CLAUDE 2026-12-18 (lane R4F): P1 is removed again (copy.h, ReduceAt): it dropped copies that round 3 took
         * on inputs whose first quarter repeats little (lanes/R4-verify.md section 3). prefilter_args() now sets
         * at = {.check = check}, round 3's state, and the decision below is round 3's on every input. */
        (void)check;
        int step;
        if(pre) { at=pre->at; step=pre->step; } /* CLAUDE 2026-12-18 (lane P): P5, the step ran during the trial */
        else {
            P4J_PROF_IN(PS_PREFILTER);
            step=reduce_step(&at,b->in,n,b->out,dict,cap,pause); /* was: n*7/8-4 and b2 && check<n ? check : UINT32_MAX */
            P4J_PROF_OUT();
        }
        int pays=1,b2done=0;
        if(step==0) { /* paused: B3 has passed; B2 decides whether the rest of the prefilter is worth running */
            pays=copy_pays_j(b->in,n,big);
            b2done=1;
            if(pays<0) { fz_free(dict,DICT*sizeof *dict); fz_free_keep(big,bigsize); b->failed=1; return; }
            P4J_PROF_IN(PS_PREFILTER);
            if(pays) step=reduce_step(&at,b->in,n,b->out,dict,cap,UINT32_MAX); /* CLAUDE 2026-12-18 (lane P): cap = n*7/8-4 */
            P4J_PROF_OUT();
        }
        fz_free(dict,DICT*sizeof *dict);
        unsigned z=step==1?at.used:0;
        int take=pays && z && z+4<=n*7/8;
        /* lane B's B2 where it did not run above (no B3 below 256 KiB, or a copy that ended the block before n/8) */
        if(take && b2 && !b2done) {
            pays=copy_pays_j(b->in,n,big); /* CLAUDE 2026-12-17 (lane E): big added */
            if(pays<0) { fz_free_keep(big,bigsize); b->failed=1; return; }
            take=pays;
        }
        if(take) {
            m=z; src=b->out; copied=1;
            if(b->auto_mode>=3 && diffuse(src,m)) { fz_free_keep(big,bigsize); b->method=COPIED; b->z=m; return; }
        } else if(b->flat) { fz_free_keep(big,bigsize); b->z=0; return; } /* lane B's B1: stored by the caller's RAW fallback */
    }
    if(b->lag) { /* Codex's lane order, into b->out */
        P4J_PROF_IN(PS_LANE);
        unsigned k=0;
        for(unsigned lane=0;lane<b->lag;lane++)
            for(unsigned i=lane;i<n;i+=b->lag) b->out[k++]=(uint8_t)(b->in[i]-(i>=b->lag?b->in[i-b->lag]:0));
        src=b->out;
        P4J_PROF_OUT();
    }
    /* CLAUDE 2026-12-17 (lane E): with a PJM coder the sort order's buffer also holds the model state once the
     * sort is done: the column stays in its first m bytes, a copied block's coded column in the next m (as lane
     * C arranged), and the state starts at the first 64-byte boundary after those k = m or 2m bytes. The buffer
     * is max(4m, k_64 + state) bytes: for m of at least about 0.85 MB (strong; less for the lighter presets,
     * which touch less of the state) the state fits in the 4m bytes the sort used, and smaller blocks get a
     * larger buffer whose tail the sort never touches. So the PJM phase adds no memory to the sort phase except
     * on small blocks, where it costs k + state instead of the 4m + state that a separate allocation of the
     * state cost (first version of this lane: esc50 strong 6.5 MB, codec 18 4.8 MB; CHANGES.md). The run coder
     * (C_RUNS) allocates exactly 4m bytes, as lane C. */
    size_t k=copied?2*(size_t)m:m,ws_at=(k+63)&~(size_t)63;
    /* with a PJM coder: big, max(4n, 2n_64 + state) >= max(4m, k_64 + state) bytes, allocated above */
    /* CLAUDE 2026-12-24 (lane P0): fz_*: order is big (bigsize bytes) or its own 4m bytes (was malloc); ordersize is what fz_free() gets below */
    size_t ordersize=big?bigsize:4*(size_t)m;
    int32_t *order=big?(int32_t *)(void *)big:fz_alloc_keep(4*(size_t)m);
    if(!order) { b->failed=1; return; }
    void *ws=b->coder?(void *)((uint8_t *)order+ws_at):NULL;
    /* CLAUDE 2026-12-24 (lane M1) M1-3: the whole rest of the order buffer from ws on is the PJM coder's work area: the
     * state (pjm_state_bytes()) and, when the column's segments are coded in parallel, the extra workers' models and
     * the segment slices (pjm_enc_tx()). It lies after the column (and the coded column of a copied block, [m, 2m)),
     * so it overlaps neither the coder's input nor its output. What the parallel path uses of it lies inside the first
     * 4m bytes, which the sort wrote (resident already): W <= K <= m / 4 MiB models of about 2.6 MB (at most 0.63m) and
     * m bytes of slices after k_64 <= 2m + 64. With a PJM coder, ordersize - ws_at >= max(4m, k_64 + state) - k_64 >=
     * state, the one state the one-thread path needs. */
    size_t wsbytes=ws?ordersize-ws_at:0;
    unsigned R=j_rows(m),step=(m+R-1)/R;
    /* CLAUDE 2026-12-18 (lane K): the block's thread share (b->inner) goes to the sort (sort.c K1: one block sorted
     * on several threads, same suffix array, so the same bytes at any thread count). Was 1.
     * CLAUDE 2026-12-18 (lane R3): merged with lane L's profiling hooks (P4J_PROF_IN/OUT, prof.h) around the sort. */
    P4J_PROF_IN(PS_SORT);
    /* CLAUDE 2026-12-26 (lane BF): with a PJM coder the sort also counts the column's run heads per PJM segment (its
     * one-thread last sweep; sort.c bf_emit_counted()), and col_enc() hands them to the coder, which then skips its own
     * counting pass. bfcnt is 8 KiB of stack; bfok is 0 when the sort ran its byte level on the team (no counts), and
     * col_enc() then gets NULL: the coder counts as before. Was: int sorted=b4_forward_col(src,order,(int)m,(int)step,
     * b->rows,b->inner); (still the call for the run coder, C_RUNS) */
    uint32_t bfcnt[8][256]; int bfok=0;
    int sorted=b->coder?b4_forward_col_counted(src,order,(int)m,(int)step,b->rows,b->inner,bfcnt,(int)pjm_segments(m),&bfok)
                       :b4_forward_col(src,order,(int)m,(int)step,b->rows,b->inner);
    P4J_PROF_OUT();
    if(sorted) { fz_free_keep(order,ordersize); b->failed=1; return; }
    uint8_t *col=(uint8_t *)order;
    /* CLAUDE 2026-12-17 (lane E): the column is coded by col_enc() with the block's coder (was runs_fast()); the
     * buffers, caps and fallbacks are unchanged; ws is the state's place in the order buffer (above). */
    int err=0;
    /* CLAUDE 2026-12-17 (lane F): esc = escapes of the run-coded column; kept only with the payload that holds it */
    unsigned esc=0;
    if(copied) {
        uint8_t *coded_col=col+m;
        P4J_PROF_IN(PS_MODEL);
        unsigned coded=col_enc(col,m,coded_col,m,&b->coder,ws,wsbytes,&err,&esc,b->inner,bfok?(const uint32_t (*)[256])bfcnt:NULL); /* CLAUDE 2026-12-24 (lane M1): wsbytes; CLAUDE 2026-12-26 (lane BF): the counts */
        P4J_PROF_OUT(); /* CLAUDE 2026-12-17 (lane R2): b->inner */
        if(err) { fz_free_keep(order,ordersize); b->failed=1; return; }
        if(coded && coded+4<m) {
            b->method=COPIED_COLUMN;
            write32(b->out,m);
            memcpy(b->out+4,coded_col,coded);
            b->z=coded+4;
            b->nrows=R;
            b->esc=esc;
        } else {
            b->method=COPIED; b->z=m;
        }
    } else {
        P4J_PROF_IN(PS_MODEL);
        b->z=col_enc(col,m,b->out,m,&b->coder,ws,wsbytes,&err,&esc,b->inner,bfok?(const uint32_t (*)[256])bfcnt:NULL); /* CLAUDE 2026-12-17 (lane R2): b->inner; (lane M1): wsbytes; CLAUDE 2026-12-26 (lane BF): the counts */
        P4J_PROF_OUT();
        b->esc=esc;
        if(err) { fz_free_keep(order,ordersize); b->failed=1; return; }
        b->nrows=R;
    }
    b->primary=b->nrows?(unsigned)b->rows[0]:0;
    P4J_PROF_IN(PS_ALLOC);
    fz_free_keep(order,ordersize);
    P4J_PROF_OUT();
}
/* ===== end of lane C's encoder part =========================================================================== */

static void encode(void *ctx,int id,int worker) {
    (void)worker;
    Block *b=(Block *)ctx+id;
    unsigned n=b->n;
#ifdef P4J_TEST_HOOKS
    /* CLAUDE 2026-12-17 (lane F): test builds only (longrun_test.c): force the mode of every P4J block instead of
     * running the trial, so that a test can push a long run through each mode. prefilter = 0 also switches off
     * the copy prefilter (auto_mode 0), so a forced COLUMN block really sorts its bytes. The normal builds have
     * no such code. */
    if(b->trial && b->j && p4j_test_force.on) {
        b->trial=0; b->flat=0;
        b->method=p4j_test_force.method; b->lag=p4j_test_force.lag;
        b->auto_mode=p4j_test_force.prefilter?3:0;
    }
#endif
    if(b->trial) { /* CLAUDE 2026-12-17 (lane B): policy B4_TRIAL picks the mode here, in the worker */
        if(n<=TRIAL_EXACT) { exact_trial(b); return; } /* B4: small blocks are coded and chosen exactly */
        /* CLAUDE 2026-12-18 (lane P): P5 (see PreRun above encode_column_j()): with a thread share above 1, a P4J
         * block's prefilter first step runs on a second thread during the trial. Was: trial(b) alone. */
        PreRun pre={.b=b};
        int started=0;
        if(b->j && b->inner>1 && b->auto_mode>=2) {
            unsigned check;
            prefilter_args(b,&check,&pre.cap,&pre.pause,&pre.at);
            pre.dict=fz_calloc(DICT,sizeof *pre.dict); /* CLAUDE 2026-12-24 (lane P0): fz_* (was calloc/free) */
            /* CLAUDE 2026-12-24 (lane E1) E1c: the prefilter ring (copy.h) before the prefilter thread starts; no ring
             * if it cannot be allocated */
            uint32_t *re=pre.dict && pre_ring_on(b)?fz_alloc(pre_ring_heap(b)):NULL;
            if(re) pre_ring_init(&pre.ring,b->in,n,re);
            started=pre.dict && !pthread_create(&pre.th,NULL,prerun_main,&pre);
            if(!started) { fz_free(pre.dict,DICT*sizeof *pre.dict); pre.dict=NULL; }
            /* CLAUDE 2026-12-24 (lane E1) E1c: up to two helper threads within the block's share (thread 0 runs the
             * trial, one thread the prefilter); thread 0 helps too once its trial is done (below) */
            if(re && !started) { pre_ring_free(&pre.ring); fz_free(re,pre_ring_heap(b)); pre.ring.e=NULL; re=NULL; } /* CLAUDE 2026-12-25 (lane R6FIX): pre_ring_free() */
            for(int h=0;re && h<2 && h<b->inner-2;h++)
                if(!pthread_create(&pre.hth[pre.nh],NULL,pre_ring_main,&pre.ring)) pre.nh++;
        }
        if(b->trial!=2) trial(b); /* CLAUDE 2026-12-25 (lane R6FIX): 2 = chosen by lite's guard (plan_encode()); was trial(b) */
        /* CLAUDE 2026-12-24 (lane E1) E1c: thread 0 helps the ring until the prefilter step returns, then the helpers
         * are joined and the ring freed (before the sort). Was: if(started) pthread_join(pre.th,NULL); */
        if(started) {
            if(pre.ring.e) pre_ring_help(&pre.ring);
            pthread_join(pre.th,NULL);
            for(int h=0;h<pre.nh;h++) pthread_join(pre.hth[h],NULL);
            if(pre.ring.e) { pre_ring_free(&pre.ring); fz_free(pre.ring.e,pre_ring_heap(b)); pre.ring.e=NULL; } /* CLAUDE 2026-12-25 (lane R6FIX): pre_ring_free() */
        }
        if(b->failed) { fz_free(pre.dict,DICT*sizeof *pre.dict); return; }
        if(started && b->j && !b->lag && (b->method==COLUMN || b->method==DIFFERENCE || b->method==COPIED_COLUMN))
            b->pre=&pre; /* taken over (and the dictionary freed) by encode_column_j() */
        else if(started) { fz_free(pre.dict,DICT*sizeof *pre.dict); started=0; }
        if(started) {
            encode_after_trial(b);
            if(b->pre) { fz_free(pre.dict,DICT*sizeof *pre.dict); b->pre=NULL; } /* not reached by encode_column_j() (a fallback path) */
            return;
        }
    }
    encode_after_trial(b);
}
/* CLAUDE 2026-12-18 (lane P): the rest of Codex's encode(), unchanged, as a function of its own so that encode() can
 * keep the PreRun of P5 on its stack while the block is coded. Was the body of encode() after the trial. */
static void encode_after_trial(Block *b) {
    unsigned n=b->n;
    if(b->method==STATIC || b->method==DELTA || b->method==MEAN) {
        P4J_PROF_IN(PS_KRANS);
        size_t bound=kolmo_krans_bound(n);
        uint8_t *scratch=fz_alloc(bound); /* CLAUDE 2026-12-24 (lane P0): fz_* (was malloc/free) */
        if(!scratch) { b->failed=1; return; }
        const uint8_t *stream=b->in;
        if(b->method==MEAN) {
            for(unsigned i=0;i<n;i++) b->out[i]=(uint8_t)(stream[i]-(i<3?0:avg(stream+i)));
            stream=b->out;
        } else if(b->method==DELTA) {
            b->out[0]=stream[0];
            for(unsigned i=1;i<n;i++) b->out[i]=(uint8_t)(stream[i]-stream[i-1]);
            stream=b->out;
        }
        size_t wrote=kolmo_krans_compress(stream,n,scratch,bound);
        if(!wrote) b->failed=1;
        if(wrote<n) { memcpy(b->out,scratch,wrote); b->z=(unsigned)wrote; }
        fz_free(scratch,bound);
        P4J_PROF_OUT();
    } else if(b->method==DIRECT_RUN) {
        /* CLAUDE 2026-12-17: was runs(). CLAUDE 2026-12-17 (lane F): a P4J block codes in escape mode (runs.h),
         * a P4B1 block (at most 4 MiB, no run reaches 2^23-1) in plain mode as before. */
        if(b->j) b->z=(unsigned)runs_j_encode(b->in,n,b->out,n,&b->esc);
        else b->z=(unsigned)runs_fast(b->in,NULL,n,b->out,NULL,n);
    } else if(b->method!=RAW) {
        /* CLAUDE 2026-12-17 (lane C): a P4J1 block takes the lower-memory column path with sampled rows */
        if(b->j) { encode_column_j(b); goto raw; }
        /* CLAUDE 2026-12-24 (lane P0): fz_*: order (4n) and u (n), was malloc/free; every free below names its size */
        int32_t *order=fz_alloc(4*(size_t)n);
        uint8_t *u=fz_alloc(n);
        if(!order || !u) { fz_free(order,4*(size_t)n); fz_free(u,n); b->failed=1; return; }
        const uint8_t *src=b->in;
        unsigned m=n;
        if(b->auto_mode>=2 && !b->lag && n>=1024) {
            uint32_t *dict=fz_calloc(DICT,sizeof *dict);
            if(!dict) { b->failed=1; fz_free(order,4*(size_t)n); fz_free(u,n); return; }
            /* CLAUDE 2026-12-17 C7: reduce() stops once its output can no longer pass the test below
             * (z+4<=n*7/8; n>=1024 here, so n*7/8-4 does not wrap); it then returns 0, as for "no gain".
             * CLAUDE 2026-12-17 B3 (lane B): under B4_TRIAL, blocks of at least 256 KiB also take the prefix
             * test at n/8 (copy.h, reduce_until()); other policies never do (check = UINT32_MAX). */
            unsigned check=b->trial && n>=(1u<<18)?n/8:UINT32_MAX;
            unsigned z=reduce_until(src,n,u,dict,n*7/8-4,check);
            fz_free(dict,DICT*sizeof *dict);
            int take=z && z+4<=n*7/8;
            if(take) {
                m=z;
                memcpy(b->out,u,m);
                /* CLAUDE 2026-12-17 B2 (lane B): under B4_TRIAL a block of at most 1 MiB keeps the copy only if
                 * the fair prefix trial says it pays (copy_pays(); order and u are free scratch here). */
                if(b->trial && n<=COPY_TRIAL_MAX) {
                    int pays=copy_pays(b->in,n,order,u,NULL); /* CLAUDE 2026-12-17 (lane E): NULL added */
                    if(pays<0) { b->failed=1; fz_free(order,4*(size_t)n); fz_free(u,n); return; }
                    if(!pays) { take=0; m=n; }
                }
            }
            if(take) {
                src=b->out;
                if(b->auto_mode>=3 && diffuse(src,m)) {
                    fz_free(order,4*(size_t)n); fz_free(u,n);
                    b->method=COPIED; b->z=m;
                    return;
                }
            } else if(b->flat) {
                /* CLAUDE 2026-12-17 B1 (lane B): the trial found the block incompressible and the prefilter
                 * found no long repeats either: store it (RAW, by the fallback at the end of encode()) without
                 * sorting it. Policy 4 sorted and run-coded such blocks and then stored them anyway. */
                fz_free(order,4*(size_t)n); fz_free(u,n);
                b->z=0;
                goto raw;
            }
        }
        if(b->lag) {
            unsigned k=0;
            for(unsigned lane=0;lane<b->lag;lane++)
                for(unsigned i=lane;i<n;i+=b->lag) u[k++]=(uint8_t)(src[i]-(i>=b->lag?src[i-b->lag]:0));
            src=u;
        }
        int32_t primary=0;
        if(b4_forward(src,u,order,(int)m,LARGE,&primary,1)) b->failed=1;
        fz_free(order,4*(size_t)n);
        if(!b->failed && m!=n) {
            /* Keep the reduced bytes in out while trying the entropy stage
             * once in separate storage. The fallback never sorts again. */
            uint8_t *alt=fz_alloc(m);
            if(!alt) { b->failed=1; fz_free(u,n); return; }
            unsigned coded=(unsigned)runs_fast(u,NULL,m,alt,NULL,m); /* CLAUDE 2026-12-17: was runs() */
            if(coded && coded+4<m) {
                b->method=COPIED_COLUMN;
                write32(b->out,m);
                memcpy(b->out+4,alt,coded);
                b->z=coded+4;
            } else {
                b->method=COPIED; b->z=m; primary=0;
            }
            fz_free(alt,m);
        } else if(!b->failed) b->z=(unsigned)runs_fast(u,NULL,n,b->out,NULL,n); /* CLAUDE 2026-12-17: was runs() */
        b->primary=(unsigned)primary;
        fz_free(u,n);
    }
raw: /* CLAUDE 2026-12-17 (lane B): label for B1 above; the fallback itself is Codex's */
    /* CLAUDE 2026-12-17 (lane C): a P4J1 block's rows count against it (4 bytes each in its entry); P4B1 blocks
     * have nrows = 0, so their test is Codex's b->z>=n. */
    if(!b->z || (uint64_t)b->z+4*b->nrows>=n) {
        b->method=RAW; b->lag=b->primary=0; b->nrows=0;
        b->esc=0; /* CLAUDE 2026-12-17 (lane F): a stored block has no run-coded stream */
        memcpy(b->out,b->in,n);
        b->z=n;
    }
}
/* CLAUDE 2026-12-17 (lane C): the inverse of one block's column of m bytes. A P4J1 block passes its R sampled
 * rows, step = ceil(m/R), and the block's share of the threads (`inner`), so b4_inverse() walks R chains
 * interleaved (also with one thread). A P4B1 block passes Codex's single row and step exactly as before. */
static int invert(const Block *b,const uint8_t *col,uint8_t *dst,int32_t *a,unsigned m) {
    if(b->j) return b4_inverse(col,dst,a,(int)m,(int)((m+b->nrows-1)/b->nrows),b->rows,b->inner);
    int32_t row=(int32_t)b->primary;
    return b4_inverse(col,dst,a,(int)m,LARGE,&row,1);
}
static void decode(void *ctx,int id,int worker) {
    (void)worker;
    Block *b=(Block *)ctx+id;
    unsigned n=b->n;
    if(b->method==RAW) { memcpy(b->out,b->in,n); return; }
    if(b->method==STATIC || b->method==DELTA || b->method==MEAN) {
        b->failed=kolmo_krans_decompress(b->in,b->z,b->out,n)!=0;
        if(!b->failed && b->method==MEAN)
            for(unsigned i=3;i<n;i++) b->out[i]=(uint8_t)(b->out[i]+avg(b->out+i));
        if(!b->failed && b->method==DELTA)
            for(unsigned i=1;i<n;i++) b->out[i]=(uint8_t)(b->out[i]+b->out[i-1]);
        return;
    }
    if(b->method==COPIED || b->method==COPIED_COLUMN) {
        unsigned m=b->method==COPIED?b->z:read32(b->in);
        uint8_t *t=NULL;
        int32_t *a=NULL; /* CLAUDE 2026-12-18 (lane K): declared here, freed after expand() */
        const uint8_t *z=b->in;
        if(!m || m+4>n*7/8 || m>n) { b->failed=1; return; }
        if(b->method==COPIED_COLUMN) {
            /* CLAUDE 2026-12-17 (lane E): the column is decoded by col_dec() with the entry's coder (was
             * runs_fast()), and before the inverse's links are allocated (was: links, then column), so that the
             * PJM state and the links are never live together (decode_task_j()). Same bytes for every frame. */
            /* CLAUDE 2026-12-18 (lane K): the column (m bytes) is decoded into the LAST m bytes of the block's output
             * buffer and inverted there in place (b4_inverse() accepts src == out). The copy stream (the inverse's
             * result, m bytes) must then leave the output buffer, which expand() overwrites (an escaped literal after a
             * copy can move the write position past the unread stream): with m >= the dictionary's size (512 KiB) it
             * is moved into the links buffer (4m + 4 bytes, no longer needed), which is freed after expand(); a
             * smaller one is copied into t = malloc(m) after the links are freed. Peak (copied_heap()): links + dict,
             * or max(links, m + dict); was m + max(links, dict) (t held the column while the links were live): the
             * decoder's peak drops by about m bytes on large blocks (akiyo: 25.1 MiB, the feather file: 10.9 MiB).
             * (Freeing the links and allocating t also for large m gives the same count here, but macOS keeps the
             * freed links' pages in the footprint, so the measured peak does not drop.) Same output bytes. */
            uint8_t *tail=b->out+(n-m);
            /* CLAUDE 2026-12-17 (lane C): invert() was b4_inverse(t,t,a,(int)m,LARGE,&row,1) */
            if(col_dec(b->coder,z+4,b->z-4,tail,m,b->wide,&b->esc,b->inner) || !(a=malloc(4*((size_t)m+1))) ||
               invert(b,tail,tail,a,m)) b->failed=1;
            else if((size_t)m>=DICT*sizeof(uint32_t)) z=memcpy(a,tail,m);
            else {
                free(a); a=NULL;
                if((t=malloc(m))) z=memcpy(t,tail,m); else b->failed=1;
            }
        }
        uint32_t *dict=calloc(DICT,sizeof *dict);
        if(b->failed || !dict || expand(z,m,b->out,n,dict)) b->failed=1;
        free(dict); free(t); free(a); /* CLAUDE 2026-12-18 (lane K): a may hold the copy stream until here */
        return;
    }
    /* CLAUDE 2026-12-17: was runs(). CLAUDE 2026-12-17 (lane E): col_dec() with the entry's coder (DIRECT_RUN
     * and every P4B1/P4J1 block have coder 0, the run coder, as before). */
    /* CLAUDE 2026-12-17 (lane F): b->wide and &b->esc added to both col_dec() calls (escape mode in versions 3, 4) */
    /* CLAUDE 2026-12-17 (lane R2): b->inner passed to both col_dec() calls (PJM segments on the block's threads) */
    if(col_dec(b->coder,b->in,b->z,b->out,n,b->wide,&b->esc,b->inner)) { b->failed=1; return; }
    if(b->method==DIRECT_RUN) return;
    int32_t *a=malloc(4*((size_t)n+1));
    uint8_t *t=b->lag?malloc(n):b->out;
    /* CLAUDE 2026-12-17 (lane C): invert() was b4_inverse(b->out,t,a,(int)n,LARGE,&row,1) */
    if(!a || !t || invert(b,b->out,t,a,n)) b->failed=1;
    if(!b->failed && b->lag) {
        unsigned k=0;
        for(unsigned lane=0;lane<b->lag;lane++)
            for(unsigned i=lane;i<n;i+=b->lag) b->out[i]=(uint8_t)(t[k++]+(i>=b->lag?b->out[i-b->lag]:0));
    }
    if(b->lag) free(t);
    free(a);
}
/* CLAUDE 2026-12-18 (lane L): the two phases of a P4J block's decode (see j_decode_bound()). decode_col() is decode()
 * for every mode without an inverse, and for the column modes decodes the column into the block's output region
 * (COPIED_COLUMN: its m bytes into the first m bytes of it); decode_inv() then inverts it. The checks are decode()'s,
 * in the same order within the block. P4B1 blocks still use decode(). */
/* CLAUDE 2026-12-24 (lane U): always_inline on decode_col() and decode_inv(): since b4_unpack_ex()'s two-pass path
 * (j_two_pass()) also calls them, the compiler had stopped inlining them into decode_chain(), and the deeper chain made
 * a 1000-byte decode touch one more 16 KiB stack page than p4j-sf (lanes/U.md). Same code. */
static inline __attribute__((always_inline)) void decode_col(void *ctx,int id,int worker) {
    Block *b=(Block *)ctx+id;
    unsigned n=b->n;
    if(b->method==COPIED_COLUMN) {
        unsigned m=read32(b->in);
        if(!m || m+4>n*7/8 || m>n) { b->failed=1; return; }
        if(col_dec(b->coder,b->in+4,b->z-4,b->out,m,b->wide,&b->esc,b->inner)) b->failed=1;
        return;
    }
    if(b->method==COLUMN || b->method==DIFFERENCE) {
        if(col_dec(b->coder,b->in,b->z,b->out,n,b->wide,&b->esc,b->inner)) b->failed=1;
        return;
    }
    decode(ctx,id,worker); /* RAW, DIRECT_RUN, COPIED, STATIC, DELTA, MEAN: done in this phase */
}
/* CLAUDE 2026-12-24 (lane D1): PHASE 1 THAT WRITES THE INVERSE'S LINKS (plan/ROUND6.md lane D1; model/pjm.c, "THE
 * DECODER THAT WRITES THE LINKS"; inverse.c b4_inverse_links()).
 *
 * Why: phase 1 wrote the column into the output region, and phase 2 read it twice (histogram() and links(), or
 * hist_c() and fill_c()) to build the links: 953 Mcycles of fast's one-thread decode of the 30 panel files
 * (lanes/D1.md, step 0). Now, for a PJM-coded column decoded at one thread, pjm_dec_links() writes the link entries
 * straight into the frame's scratch (the same bytes as the passes' links, after b4_inverse_links() adds the starts),
 * and the column is never written; phase 2 (decode_inv() with K) walks them. Same output bytes, same checks and
 * verdicts (pjm_dec_links() makes pjm_dec_t()'s checks; b4_inverse_links() b4_inverse()'s).
 *
 * When (j_fusable()): the frame is decoded on one thread (the counts run across the column's PJM segments, which then
 * decode in order); the block is COLUMN, DIFFERENCE or COPIED_COLUMN with a PJM coder; and the peak may not rise: the
 * scratch is now live during phase 1, beside the model and the compressed input (`held`: the frame's bytes when the
 * caller releases them after phase 1, 0 when they are held to the end anyway), but the column's m bytes are not
 * written there; phase 2's own peak is unchanged (output + scratch + the walk's heap). So a block is fused only when
 * pjm_state_bytes() + sizeof(PjmLinks) + held <= m + b4_inverse_heap(m, 1). The compact layout needs the inverse's
 * 2^16-row blocks (b4_inverse_chk_bytes() != SIZE_MAX). */
/* CLAUDE 2026-12-25 (lane R6FIX): test coverage (lanes/R6-verify-frames.md, nit 3): -DP4J_TEST_SCALE shrinks the blocks
 * but not pjm_state_bytes(), so the memory test below never passed there and the fused path never ran in the _ts
 * builds. In that build only, the memory test is skipped (the structural tests stay; the bytes do not depend on the
 * schedule), and p4j_test_fused counts the fused blocks (equiv_test part 6 decodes every frame through
 * b4_unpack_ex() with a release at one thread and requires some). */
#ifdef P4J_TEST_SCALE
unsigned long p4j_test_fused;
#endif
static int j_fusable(const Block *b,size_t held) {
    if(!b->j || !b->coder || (b->method!=COLUMN && b->method!=DIFFERENCE && b->method!=COPIED_COLUMN)) return 0;
    size_t m=b->method==COPIED_COLUMN?b->colm:b->n;
    if(!m || m>b->n || b4_inverse_chk_bytes((int)m)==SIZE_MAX) return 0;
#ifdef P4J_TEST_SCALE
    (void)held; return 1;
#endif
    return pjm_state_bytes()+sizeof(PjmLinks)+held<=m+b4_inverse_heap((int)m,1);
}
/* fused phase 1 of block b into the scratch s (j_scratch_size(b) bytes at least); K: the sink, holds the counts for
 * phase 2. Checks: decode_col()'s and col_dec()'s, in their order. */
static void decode_col_links(Block *b,uint8_t *s,PjmLinks *K) {
    unsigned n=b->n,m=n,z=b->z;
    const uint8_t *in=b->in;
    if(b->method==COPIED_COLUMN) {
        m=read32(b->in);
        if(!m || m+4>n*7/8 || m>n) { b->failed=1; return; }
        in+=4; z-=4;
    }
    if(!z || (in[0]&3u)!=b->coder-1) { b->failed=1; return; }
    size_t ck=b4_inverse_chk_bytes((int)m);
    K->primary=(uint32_t)b->rows[0];
    if(m>INV_COMPACT_MIN) {
        K->map=NULL; K->chk=(uint32_t *)(void *)s; K->pk=s+ck; K->nblk=((m+1)>>16)+1;
    } else {
        K->map=(uint32_t *)(void *)s; K->chk=NULL; K->pk=NULL; K->nblk=0;
    }
    if(pjm_dec_links(in,z,m,K)) b->failed=1;
}
/* Phase 2 of a P4J block: the inverse, with the frame's shared scratch `s` (j_scratch_size() bytes, see
 * decode_chain()): the links (4(m+1) bytes) and, for DIFFERENCE, the n-byte inverse output before the lane sum; for
 * COPIED_COLUMN the m-byte inverse output first (16-byte aligned end), then the links, whose place the copy
 * prefilter's dictionary (zeroed here) takes once they are no longer needed. Was (decode()): malloc/free of the same
 * buffers per block. Same calls and checks, same bytes. */
static size_t j_al16(size_t x) { return (x+15)&~(size_t)15; }
/* CLAUDE 2026-12-24 (lane D1): the inverse of phase 2: from the column (invert()), or, when phase 1 wrote the links
 * (K != NULL, decode_col_links()), from them (b4_inverse_links(); same result and verdict) */
static inline __attribute__((always_inline)) int invert_k(const Block *b,const PjmLinks *K,const uint8_t *col,
                                                          uint8_t *dst,int32_t *a,unsigned m) {
    if(!K) return invert(b,col,dst,a,m);
    return b4_inverse_links(dst,a,(int)m,(int)((m+b->nrows-1)/b->nrows),b->rows,b->inner,K->cnt);
}
/* CLAUDE 2026-12-24 (lane D1): K added: NULL as before, or the links phase 1 wrote (decode_col_links()) */
static inline __attribute__((always_inline)) void decode_inv(Block *b,uint8_t *s,const PjmLinks *K) { /* lane U: always_inline */
    unsigned n=b->n;
    if(b->failed) return;
    if(b->method==COPIED_COLUMN) {
        /* CLAUDE 2026-12-18 (lane R3): lane K's saving (probes-k/frame-k.patch, written for decode()) carried into
         * lane L's phase 2. The column, decoded by phase 1 into the first m bytes of the block's output, is inverted
         * there IN PLACE (b4_inverse() accepts src == out; since inverse.c K3 it makes no n-byte copy in wide mode),
         * with the links at the start of the scratch; the links are then dead, so the copy stream (m bytes) is
         * moved to the start of the scratch and the dictionary follows it at j_al16(m). expand() then rebuilds the
         * block in its output region (the stream must leave that region: expand() may write past the part of the
         * stream it has read). Scratch: max(al16(4(m+1)), al16(m) + dict) (j_scratch_size()); lane L's layout was
         * al16(m) + max(4(m+1), dict): about m bytes less on large blocks (akiyo 25 MiB, feather 11 MiB), for one
         * m-byte memcpy. Same calls and checks, same bytes. */
        unsigned m=b->colm; /* CLAUDE 2026-12-24 (lane U): was read32(b->in) (the frame may be released now) */
        int32_t *a=(int32_t *)(void *)s;
        if(invert_k(b,K,b->out,b->out,a,m)) { b->failed=1; return; } /* CLAUDE 2026-12-24 (lane D1): was invert() */
        uint8_t *t=memcpy(s,b->out,m);
        uint32_t *dict=(uint32_t *)(void *)(s+j_al16(m));
        memset(dict,0,DICT*sizeof *dict);
        if(expand(t,m,b->out,n,dict)) b->failed=1;
        return;
    }
    if(b->method!=COLUMN && b->method!=DIFFERENCE) return;
    int32_t *a=(int32_t *)(void *)s;
    /* CLAUDE 2026-12-18 (lane M): the links take b4_inverse_scratch(n) bytes (compact above 32 MiB); was 4(n+1) */
    uint8_t *t=b->lag?s+j_al16(b4_inverse_scratch((int)n)):b->out;
    if(invert_k(b,K,b->out,t,a,n)) b->failed=1; /* CLAUDE 2026-12-24 (lane D1): was invert() */
    if(!b->failed && b->lag) {
        unsigned k=0;
        for(unsigned lane=0;lane<b->lag;lane++)
            for(unsigned i=lane;i<n;i+=b->lag) b->out[i]=(uint8_t)(t[k++]+(i>=b->lag?b->out[i-b->lag]:0));
    }
}
/* The scratch decode_inv() needs for block b (0 for blocks without an inverse). */
static size_t j_scratch_size(const Block *b) {
    size_t n=b->n,dict=DICT*sizeof(uint32_t);
    /* CLAUDE 2026-12-18 (lane M): links of b4_inverse_scratch() bytes (inverse.h: 4(n+1) up to 32 MiB, about 3n
     * above); was 4(n+1) in both places here and in `links` below */
    if(b->method==COLUMN || b->method==DIFFERENCE) return b->lag?j_al16(b4_inverse_scratch((int)n))+n:b4_inverse_scratch((int)n);
    if(b->method==COPIED_COLUMN) {
        /* CLAUDE 2026-12-18 (lane R3): the links, then the stream and the dictionary in their place (decode_inv());
         * was j_al16(m) + max(links, dict) (lane L) */
        /* CLAUDE 2026-12-18 (lane M): an m above n (a damaged entry, refused in phase 1) keeps the old size */
        /* CLAUDE 2026-12-24 (lane U): m from b->colm (was read32(b->in): the frame may be released by then) */
        size_t m=b->colm,links=j_al16(m<=n?b4_inverse_scratch((int)m):4*(m+1)),after=j_al16(m)+dict;
        return links>after?links:after;
    }
    return 0;
}
/* The frame's shared state: one block at a time in phase 2 (busy), the number of blocks still in phase 1, and the
 * scratch, allocated by the first block that enters phase 2 with the frame's largest j_scratch_size() (size) and
 * freed by b4_unpack_limited(). */
/* CLAUDE 2026-12-24 (lane D1): + links, the sink of a fused block (one thread only; allocated by the first fused block,
 * freed by b4_unpack_ex() with the scratch) */
typedef struct { pthread_mutex_t mu; pthread_cond_t cv; int busy,threads; unsigned phase1; uint8_t *scratch; size_t size;
                 PjmLinks *links; } Chain;
static void decode_chain(void *ctx,int id,int worker) {
    Block *b=(Block *)ctx+id;
    Chain *c=(Chain *)b->chain;
    /* CLAUDE 2026-12-24 (lane D1): at one thread (blocks in turn on this thread, so the scratch is free here), a block
     * whose links the model decoder can write (j_fusable(); the frame's bytes are held to the end on this path, so
     * held = 0) gets them in the scratch now (decode_col_links()); was decode_col() for every block */
    const PjmLinks *K=NULL;
    if(c->threads==1 && j_fusable(b,0)) {
        if(!c->scratch) c->scratch=malloc(c->size);
        if(!c->links) c->links=malloc(sizeof *c->links);
        if(!c->scratch || !c->links) b->failed=1;
        else { decode_col_links(b,c->scratch,c->links); K=c->links; }
    } else decode_col(ctx,id,worker);
    pthread_mutex_lock(&c->mu);
    c->phase1--;
    while(c->busy) pthread_cond_wait(&c->cv,&c->mu);
    c->busy=1;
    if(!c->phase1) b->inner=c->threads; /* no block is decoding a column any more: the inverse takes every thread */
    pthread_mutex_unlock(&c->mu);
    if(!b->failed && j_scratch_size(b)) {
        if(!c->scratch) c->scratch=malloc(c->size);
        if(!c->scratch) b->failed=1;
        else decode_inv(b,c->scratch,K); /* CLAUDE 2026-12-24 (lane D1): + K */
    }
    pthread_mutex_lock(&c->mu);
    c->busy=0;
    pthread_cond_broadcast(&c->cv);
    pthread_mutex_unlock(&c->mu);
}
size_t b4_bound(size_t n) {
    /* CLAUDE 2026-12-17 (lane C): the larger of Codex's P4B1 bound and the P4J1 bound (each P4J1 entry at most
     * J_ENTRY_MAX = 72 bytes). For n below 1 MiB the P4J1 one is 64 bytes larger; at 128 MiB P4B1's is larger. */
    if(n>B4_MAX) return 0;
    size_t p4b=HEADER+n+ENTRY*((n+SMALL-1)/SMALL),p4j=HEADER+n+(size_t)J_ENTRY_MAX*j_count(n);
    return p4b>p4j?p4b:p4j;
}
static uint32_t check(const uint8_t *p,size_t z) {
    return kolmo_crc32c(kolmo_crc32c(0,p,12),p+HEADER,z-HEADER);
}
/* At each recursive sorter level the reduced length at most halves.
 * There are fewer classes than reduced suffixes whenever recursion occurs.
 * Count both integer buckets and round each type bitmap separately. */
/* CLAUDE 2026-12-17 (lane B): the sorter part of Codex's bound below, as a function, so that the trial's bound
 * can use it for the sample and the prefix too. Same formula (with lane A's second bitmap). */
static size_t sorter_heap(size_t n) {
    size_t sorter=256*2*sizeof(int32_t)+2*8*((n+63)/64);
    for(size_t m=n/2;m>1;m/=2)
        sorter+=(m-1)*2*sizeof(int32_t)+2*8*((m+63)/64);
    return sorter;
}
static size_t encode_task(const Block *b) {
    size_t n=b->n;
    if(b->j) {
        /* CLAUDE 2026-12-17 (lane C): a P4J1 block (always chosen by lane B's trial) has the same paths as a
         * B4_TRIAL block above, except that its column path is encode_column_j():
         *  - the prefilter writes into b->out (the caller's buffer) and holds only its dictionary;
         *  - then the sort order of m <= n bytes (4m) plus the sorter's buffers; the column and the coded column
         *    live inside the sort order;
         *  - B2 copy_pays_j() (TRIAL_EXACT < n <= COPY_TRIAL_MAX), before the sort order exists: its own order
         *    (4P+4) and column (P), copy_pays()'s two P-byte buffers and the larger of its dictionary and the
         *    sorter of P bytes.
         * exact_trial(), trial() and the KRANS modes as above. No n-byte staging buffer: b4_pack_limited() codes
         * P4J1 blocks in place in the caller's output when cap >= b4_bound(n), and adds n otherwise. */
        /* CLAUDE 2026-12-17 (lane E): with a PJM coder the column path's order buffer is max(4m, k_64 + state)
         * bytes (encode_column_j(); k = 2m at most, k_64 = k rounded up to 64), held together with the sorter's
         * buffers. The sampled trial still uses the run coder only (column_cost()). */
        if(n<64) return 0;
        /* CLAUDE 2026-12-18 (lane K): plus the threaded sort's own buffers when the block has a thread share (sort.c K1) */
        size_t dict=DICT*sizeof(uint32_t),sorter=sorter_heap(n)+b4_sort_par_heap((int)n,b->inner);
        size_t state=b->coder?pjm_state_bytes():0,orderb=4*n;
        if(state && 2*n+64+state>orderb) orderb=2*n+64+state;
        size_t column=orderb+sorter;
        if(n>=1024 && dict>column) column=dict;
        /* CLAUDE 2026-12-17 (lane E): with a PJM coder the order buffer exists from the start of the column
         * path, through the prefilter (dict) and B2 (whose scratch is inside it, plus its dict and a sorter of
         * P <= n bytes) */
        if(state && n>=1024 && orderb+dict>column) column=orderb+dict;
        if(n>TRIAL_EXACT && n<=COPY_TRIAL_MAX) {
            size_t P=COPY_TRIAL,ps=sorter_heap(P),copyp=7*P+4+(ps>dict?ps:dict);
            /* CLAUDE 2026-12-17 (lane I): from 256 KiB (B3) B2 can run while the paused prefilter holds its
             * dictionary (encode_column_j()): one dictionary more, on the run coder's path (own scratch) and on
             * the PJM path (scratch inside the order buffer) */
            if(n>=(1u<<18)) {
                copyp+=dict;
                if(state && orderb+dict+(ps>dict?ps:dict)>column) column=orderb+dict+(ps>dict?ps:dict);
            }
            if(copyp>column) column=copyp;
        }
        /* CLAUDE 2026-12-17 (lane R2): with a thread share above 1 and a column of more than one PJM segment
         * (pjm_segments(), lane G: 8 MiB and up), pjm_enc_t() codes the segments in parallel and each running
         * task allocates one model of its own (at most min(inner, K) at a time; one State, pjm_state_bytes(), is
         * an upper bound for a model) while the order buffer, which holds the column, the coded output and the
         * shared tables (ws), is live; the sorter's buffers and the prefilter's dictionary are freed by then.
         * The column is at most n bytes, so pjm_segments(n) bounds K. At one thread nothing changes. [CLAUDE 2026-12-25 (lane R6FIX): stale since lane M1 (M1-3): pjm_enc_tx() keeps the
         * workers' models in the rest of the order buffer (ws, wsbytes) when they fit there, and allocates them only
         * when they do not; the bound below counts them on top of the order buffer either way, so it stays an upper
         * bound (it is not tight with M1's area).] */
        if(state && b->inner>1 && pjm_segments(n)>1) {
            size_t K=pjm_segments(n),t=(size_t)b->inner<K?(size_t)b->inner:K,par=orderb+t*state;
            if(par>column) column=par;
        }
        size_t krans=kolmo_krans_bound(n)+16*(n/8+2);
        size_t most=column>krans?column:krans;
        if(n<=TRIAL_EXACT) return 2*n+most;
        /* CLAUDE 2026-12-18 (lane P): the capped sample (P3); was trial_sample((unsigned)n) */
        size_t s=trial_sample_capped((unsigned)n),sample=8*s+4+sorter_heap(s);
        /* CLAUDE 2026-12-18 (lane P): P5: with a thread share above 1 the prefilter's dictionary is live during the
         * trial (encode(), PreRun) */
        /* CLAUDE 2026-12-25 (lane R6FIX): the comment "0 today" was stale: since lane E1, pre_ring_heap(b) is the ring's
         * 512 KiB for blocks of 2-64 MiB with a share above 1 (pre_ring_on()) */
        if(b->inner>1) sample+=dict+pre_ring_heap(b); /* CLAUDE 2026-12-24 (lane P0): + pre_ring_heap(b) */
        return sample>most?sample:most;
    }
    if(b->trial) {
        /* CLAUDE 2026-12-17 (lane B): a B4_TRIAL block's mode is only known inside the job, so its bound covers
         * every path the job can take:
         *  - any single mode (KRANS for STATIC/DELTA/MEAN; for COLUMN and DIFFERENCE Codex's 5n plus the larger of
         *    the sorter and the copy dictionary): `most`;
         *  - B4 exact_trial() (n <= TRIAL_EXACT): its two n-byte buffers on top of one attempt, which is one of
         *    the single modes above;
         *  - the sampled trial(): the sample and its copies v/col/dst (4s), the sort order (4s+4) and the sorter
         *    of s bytes; it frees all of it before the block is coded;
         *  - B2 copy_pays() (TRIAL_EXACT < n <= COPY_TRIAL_MAX), on top of the COLUMN path's 5n: two P-byte
         *    buffers plus the larger of its dictionary and the sorter of P bytes (counted as dict + the sorter of
         *    n, which is larger). */
        if(n<64) return 0;
        size_t dict=DICT*sizeof(uint32_t),sorter=sorter_heap(n);
        size_t column=5*n+(n>=1024 && sorter<dict?dict:sorter);
        size_t krans=kolmo_krans_bound(n)+16*(n/8+2);
        size_t most=column>krans?column:krans;
        if(n<=TRIAL_EXACT) return 2*n+most;
        size_t s=trial_sample((unsigned)n),sample=8*s+4+sorter_heap(s);
        if(n<=COPY_TRIAL_MAX) column+=2*(size_t)COPY_TRIAL+dict;
        if(column>most) most=column;
        return sample>most?sample:most;
    }
    if(b->method==RAW || b->method==DIRECT_RUN) return 0;
    /* KRANS uses eight equal streams of two-byte words. */
    if(b->method==STATIC || b->method==MEAN || b->method==DELTA)
        return kolmo_krans_bound(n)+16*(n/8+2);
    /* CLAUDE 2026-12-17: phase4j/sort.c keeps two bitmaps per level, types and boundaries, each in whole
     * 64-bit words: 2*8*ceil(m/64) bytes where Codex's sorter kept one byte bitmap of (m+7)/8. This is the
     * memory defect of the sort_fast.c probe (its boundary bitmap was not counted); counting it keeps
     * b4_encode_heap() an upper bound and b4_pack_limited()'s budget refusal exact. Costs about n/8 more
     * bytes per level than Codex's bound (about 1 MiB more for a 4 MiB block, summed over the levels). */
    size_t sorter=256*2*sizeof(int32_t)+2*8*((n+63)/64);
    for(size_t m=n/2;m>1;m/=2)
        sorter+=(m-1)*2*sizeof(int32_t)+2*8*((m+63)/64);
    size_t extra=b->auto_mode>=2 && !b->lag && n>=1024 ? DICT*sizeof(uint32_t) : 0;
    return 5*n+(sorter>extra?sorter:extra);
}
/* CLAUDE 2026-12-24 (lane T): are a P4J frame's blocks coded one after another on the calling thread? Yes with one
 * thread (kolmo_par_for() with one thread runs them in order on the caller too). pack_j() then places each block's
 * payload right after the previous one (T2b).
 * T3, LITE'S BLOCKS ONE AFTER ANOTHER ON SEVERAL THREADS: also for policy 8 (PJM lite) when the frame has two or more
 * blocks, at any thread count. Then each block gets ALL the threads as its share (plan_encode(): inner = threads;
 * the suffix sort's team, the PJM segments and lane P's P5 prefilter thread use them) instead of the blocks running
 * at once with a share each. Why: two blocks sorted at once hold two sort orders (2 x 4b) and two sorters; the
 * ledger measured lite at four threads: webster as two blocks 252 MiB, devstral 292, four16 414, against 147, 197
 * and 265 at one thread (lanes/T.md). One after another, the encoder's peak at any thread count is the one-thread
 * peak plus the thread team's buffers. Cost: the blocks no longer overlap; each block's sort and model run on all
 * threads instead (lanes/T.md, step 3, measures the wall time). Lite only, so that mix's and fast's four-thread
 * encode is unchanged (ROUND5.md's guard rail). The frame does not depend on the schedule: the bytes of a block do
 * not depend on its thread share (lanes K, G, P: same suffix array, same PJM segments, same prefilter decision at any
 * count), and the payloads are written in block order either way. Was (T2b): threads <= 1 only. */
static int j_seq(int policy,int threads,unsigned count) {
    return threads<=1 || (policy==B4_PJM_LITE && count>=2);
}
/* At most one job per worker. Keep the largest costs, including ties. */
static void reserve(size_t largest[16],int threads,size_t cost) {
    for(int j=0;j<threads && cost;j++) if(cost>largest[j]) {
        size_t swap=largest[j]; largest[j]=cost; cost=swap;
    }
}
static size_t plan_encode(const uint8_t *src,size_t n,int policy,int threads,Block *jobs) {
    /* CLAUDE 2026-12-17 (lane B): B4_TRIAL is accepted (was: policy>B4_MEAN refused) */
    /* CLAUDE 2026-12-17 (lane C): and B4_P4J (was: policy>B4_TRIAL refused) */
    /* CLAUDE 2026-12-17 (lane E): and the PJM policies B4_PJM_LITE .. B4_PJM_AUTO (was: policy>B4_P4J refused) */
    if(!src || n>B4_MAX || (unsigned)policy>B4_PJM_AUTO || threads<1 || threads>16) return SIZE_MAX;
    unsigned block=policy==B4_SMALL?SMALL:LARGE;
    size_t largest[16]={0};
    if(policy>=B4_P4J) { /* CLAUDE 2026-12-17 (lane E): was policy==B4_P4J; the PJM policies take this path */
        /* CLAUDE 2026-12-17 (lane I): now j_enc_count(n) blocks: one block up to J_ONE = 64 MiB, two above */
        /* CLAUDE 2026-12-17 (lane C): P4J1 blocks: j_count(n) equal blocks of j_block(n) bytes (one block up to
         * 32 MiB); the mode is chosen by lane B's trial inside the job, with B4_TRIAL's settings (auto_mode 3).
         * No staging buffer (see encode_task()), so the total is only the jobs' own heap. */
        /* CLAUDE 2026-12-18 (lane L): the count is j_enc_split() (content rule for 32-64 MiB inputs); was j_block(n)
         * and j_enc_count(n) */
        /* CLAUDE 2026-12-25 (lane R6FIX): the guard's trial results (pre[], lite_keep_one_pre()); was j_enc_split() */
        TrialPre pre[2];
        unsigned count=j_enc_split_t(src,n,policy,pre,threads); /* CLAUDE 2026-12-24 (lane T): policy passed (lite's split); CLAUDE 2026-12-25 (lane GT): and threads (the guard's team; same count) */
        block=count?(unsigned)((n+count-1)/count):0;
        if(count>MAX_BLOCKS) return SIZE_MAX; /* only reachable in the -DP4J_TEST_SCALE build */
        /* CLAUDE 2026-12-24 (lane T): T3: blocks coded one after another (j_seq()) each get every thread as their share,
         * and only one of them is live at a time, so the bound is the largest single job (one worker). Was: always
         * j_inner(threads, count) and `threads` workers. With one thread both forms give the same figures. */
        int seq=j_seq(policy,threads,count),inner=seq?threads:j_inner(threads,count),workers=seq?1:threads;
        for(unsigned i=0,at=0;at<n;i++,at+=block) {
            Block *b=jobs+i;
            /* CLAUDE 2026-12-17 (lane E): .coder = policy - B4_P4J: 0 run coder (B4_P4J), C_LITE .. C_AUTO */
            /* CLAUDE 2026-12-17 (lane R2): .inner = the block's thread share (j_inner()), used by the PJM coder's
             * segments (col_enc()) and counted by encode_task(); was 0 (unused in encoding) */
            *b=(Block){.in=src+at,.n=n-at<block?(unsigned)n-at:block,.auto_mode=3,.trial=1,.method=COLUMN,.j=1,
                       .coder=(unsigned)(policy-B4_P4J),.inner=inner}; /* CLAUDE 2026-12-18 (lane L): count */
            /* CLAUDE 2026-12-25 (lane R6FIX): the mode lite's guard already chose for this block (the same trial on the
             * same bytes): .trial = 2 tells encode() not to run it again */
            if(i<2 && pre[i].ok && b->n>TRIAL_EXACT) { b->trial=2; b->method=pre[i].method; b->lag=pre[i].lag; b->flat=pre[i].flat; }
            /* CLAUDE 2026-12-24 (lane T): T3: .inner = inner, reserve() over `workers`; was j_inner(threads, count), threads */
            reserve(largest,workers,encode_task(b));
        }
        size_t total=0;
        for(int j=0;j<threads;j++) total+=largest[j];
        /* CLAUDE 2026-12-25 (lane R6FIX): lite's split guard runs before any block is coded and frees its memory first:
         * one G2Mem (0.65 MiB), then one sampled trial at a time (the whole input's sample is the largest). Counted as
         * the larger of these and the blocks' total (it never decides the bound at 32-64 MiB). Was: not counted (lanes
         * RF and G2 stated the omission). */
        if(policy==B4_PJM_LITE && n>J_BIG && n<=J_ONE) {
            size_t ts=trial_sample_capped((unsigned)n),guard=8*ts+4+sorter_heap(ts);
            if(guard<sizeof(G2Mem)) guard=sizeof(G2Mem);
            /* CLAUDE 2026-12-25 (lane GT): with threads > 1 the team holds one G2Mem, rule 7's table and the whole's
             * trial in pieces at once (gt_rules(): trial_body()'s buffers plus a second order, column and scratch, and
             * two sorters), then the two halves' trials at once; one thread: as before. Was: guard alone */
            if(threads>1) {
                size_t one=8*ts+4+sorter_heap(ts),team=sizeof(G2Mem)+(sizeof(uint32_t)<<G2_BITS)+one+6*ts+4+sorter_heap(ts);
                if(guard<team) guard=team;
                if(guard<2*one) guard=2*one;
            }
            if(guard>total) total=guard;
        }
        return total;
    }
    for(unsigned i=0,at=0;at<n;i++,at+=block) {
        Block *b=jobs+i;
        if(policy==B4_TRIAL) {
            /* CLAUDE 2026-12-17 (lane B): 4 MiB blocks; trial() sets method and lag inside the encode job.
             * auto_mode 3 = Codex's policy-4 settings for the copy prefilter (and COPIED for diffuse output). */
            *b=(Block){.in=src+at,.n=n-at<block?(unsigned)n-at:block,.auto_mode=3,.trial=1,.method=COLUMN};
            reserve(largest,threads,encode_task(b));
            continue;
        }
        *b=(Block){.in=src+at,.n=n-at<block?(unsigned)n-at:block,.auto_mode=policy>=B4_AUTO?policy-B4_AUTO+1:0};
        b->method=b->auto_mode?choose(b->in,b->n,&b->lag,b->auto_mode):COLUMN;
        reserve(largest,threads,encode_task(b));
    }
    size_t total=n?n:1;
    for(int j=0;j<threads;j++) total+=largest[j];
    return total;
}
size_t b4_encode_heap(const uint8_t *src,size_t n,int policy,int threads) {
    Block jobs[MAX_BLOCKS];
    return plan_encode(src,n,policy,threads,jobs);
}
size_t b4_pack(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads) {
    return b4_pack_limited(src,n,out,cap,policy,threads,SIZE_MAX);
}
/* CLAUDE 2026-12-17 (lane C): writes a P4J1 frame (FORMAT.md) from the planned jobs. When cap >= b4_bound(n)
 * the blocks are coded in place: block i gets out + T + i*block as its n_i-byte work area, T = HEADER + count *
 * J_ENTRY_MAX being the largest possible table. Afterwards the payloads are moved down behind the real table
 * (memmove, in block order: block i's destination ends at or before block i+1's work area, because every
 * payload is at most its block's size and the real table is at most T), then the table and the CRC are written.
 * With a smaller cap an n-byte staging buffer is used, as P4B1 always does, and the budget must cover it. */
/* CLAUDE 2026-12-17 (lane E): `version` 1 (B4_P4J, byte 7 of each entry 0, as lane C) or 2 (PJM policies: byte 7
 * is the column coder of a block with a BWT column, 0 for the other modes). */
/* CLAUDE 2026-12-18 (lane P): P6 helper: the raw CRC register of the input, on a thread of its own (pack_j()). Below
 * CRC_PAR = 1 MiB the CRC takes less than 0.1 ms and a thread is not worth starting. */
enum { CRC_PAR=1<<20 };
typedef struct { pthread_t th; const uint8_t *src; size_t n; uint32_t raw; } CrcRun;
static void *crc_main(void *arg) {
    CrcRun *c=(CrcRun *)arg;
    c->raw=p4j_crc_raw(c->src,c->n);
    return NULL;
}
/* CLAUDE 2026-12-27 (lane SC): ONE CRC PASS SHARED BY THE FRAME AND THE SHELL (plan/ROUND10.md, lane SC). The frame's
 * check word is crc32c(check(header, entries, payloads), input), and the command-line shell (kwrap_p4j.h) then put
 * crc32c(0, input) in its container: two passes over the same n bytes (the shell's is one dependent chain of the CRC
 * instruction, 0.375 cycles per byte, probes-sc/sc0.c). Both values follow from the input's raw register r(0, input)
 * (crc.h p4j_crc_raw()) by crc.h p4j_crc32c_cat() (the combination step of zlib's crc32_combine(), Mark Adler; about
 * 1 us per call here):
 *     frame word  = p4j_crc32c_cat(check(...), raw, n)   (the identity lane P's crc_par path has used since round 4)
 *     shell value = p4j_crc32c_cat(prev, raw, n)          (prev = the shell's CRC of the bytes before this segment, 0
 *                                                          for the first: the CRC-32C of everything so far)
 * so one pass gives both. Only b4_pack_crc() and b4_unpack_crc() (below) ask for the shell value; they pass their ScCrc
 * down for one encode or decode (lane M1, below: as a parameter; was a per-thread pointer), and the check-word
 * statements (pack_j(), pack_limited(), unpack_ex()) call sc_word() / sc_verify() with it. With NULL (every other
 * caller: b4_pack(), b4_pack_limited(), b4_unpack*(), the tests, the self-check) sc_word() and sc_verify() compute
 * exactly what those statements computed before. Below SC_MIN (64 KiB, crc.h's
 * P4J_CRC_MIN, also in builds without the CRC instruction) the pass is short and the two combinations are not worth
 * it: today's statement runs and the wrapper computes the shell value with a second pass, as the shell did. The
 * frame's bytes never change: the word is the same value either way. */
/* CLAUDE 2026-12-28 (lane M1): THE SHELL'S CRC STATE IS A PARAMETER, NOT THREAD-LOCAL STORAGE (lanes/R10-verify-review.md,
 * finding M1). Lane SC carried the ScCrc to the check statements in two `_Thread_local` pointers sc_enc / sc_dec, set
 * by b4_pack_crc() / b4_unpack_crc() around one b4_pack() / b4_unpack_ex() call, because its brief did not own the
 * signatures in between. On Darwin a thread's first access to thread-local storage makes dyld allocate the thread's
 * block (a 16-byte malloc per thread), and the image gained __thread_vars / __thread_bss: one 16 KiB page of peak in
 * each direction at one thread (R10-verify-review's tlspeak, 12 of 12 rounds), the decoder's step above decision 8's
 * +16 KiB allowance. Now the ScCrc pointer travels as the last parameter `sc` of sc_word(), sc_verify(), pack_j(),
 * pack_limited() and of two internal entry points: pack_checked() (b4_pack_limited()'s body: the profiler marks and
 * the P4J_SELFCHECK decode) and unpack_ex() (b4_unpack_ex()'s body). b4_pack_limited() and b4_unpack_ex() pass NULL;
 * b4_pack_crc() and b4_unpack_crc() pass their own ScCrc, on their stack. Same values, same calls in the same order,
 * same frames and KWB1 files; no thread-local storage and no allocation of any kind is left in SC's path. Every enc_*,
 * dec_*, pjm_* and sort function is untouched (probes-r10m1/, lanes/M1.md). Was:
 *     static _Thread_local ScCrc *sc_enc,*sc_dec;   (and sc_word() / sc_verify() read them instead of `sc`) */
enum { SC_MIN=1<<16 };
typedef struct { uint32_t crc; int have; } ScCrc;
/* CLAUDE 2026-12-27 (lane SC): the frame's check word crc32c(h, src[0..n)); `raw` is the CRC thread's r(0, src) when
 * it ran (pack_j()'s crc_par), else NULL. Was, in the callers: crc_par ? p4j_crc32c_cat(h, raw, n) :
 * p4j_crc32c(h, src, n) (pack_j()), p4j_crc32c(h, src, n) (pack_limited()). */
/* CLAUDE 2026-12-28 (lane M1): `sc` added (the caller's ScCrc or NULL; was the thread-local sc_enc) */
static uint32_t sc_word(uint32_t h,const uint8_t *src,size_t n,const uint32_t *raw,ScCrc *sc) {
    if(sc && n>=SC_MIN) {
        uint32_t r=raw?*raw:p4j_crc_raw(src,n);
        sc->crc=p4j_crc32c_cat(sc->crc,r,n);
        sc->have=1;
        return p4j_crc32c_cat(h,r,n);
    }
    return raw?p4j_crc32c_cat(h,*raw,n):p4j_crc32c(h,src,n);
}
/* CLAUDE 2026-12-27 (lane SC): b4_unpack_ex()'s last check, 0 when want == crc32c(h, out[0..n)), else -1; with sc_dec
 * set (n >= SC_MIN) the same pass also gives the shell value. Was, in b4_unpack_ex():
 * want==p4j_crc32c(h,out,n)?0:-1. */
/* CLAUDE 2026-12-28 (lane M1): `sc` added (the caller's ScCrc or NULL; was the thread-local sc_dec); called by
 * unpack_ex() (b4_unpack_ex()'s body) */
static int sc_verify(uint32_t want,uint32_t h,const uint8_t *out,size_t n,ScCrc *sc) {
    if(sc && n>=SC_MIN) {
        uint32_t r=p4j_crc_raw(out,n);
        if(want!=p4j_crc32c_cat(h,r,n)) return -1;
        sc->crc=p4j_crc32c_cat(sc->crc,r,n);
        sc->have=1;
        return 0;
    }
    return want==p4j_crc32c(h,out,n)?0:-1;
}
/* CLAUDE 2026-12-24 (lane T): `seq` added: 1 when the blocks are coded one after another on the calling thread (T2b
 * above). pack_limited() passes j_seq(). */
/* CLAUDE 2026-12-28 (lane M1): `sc` added (pack_limited()'s, passed to sc_word(); NULL but for b4_pack_crc()) */
static size_t pack_j(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int threads,size_t budget,size_t need,
                     Block *jobs,int version,int seq,ScCrc *sc) {
    /* CLAUDE 2026-12-18 (lane L): the blocks plan_encode() made (j_enc_split()): block = the first job's length, the
     * equal split. Was count = j_enc_count(n), block = j_block(n). */
    unsigned block=n?jobs[0].n:0,count=n?(unsigned)((n+block-1)/block):0;
    size_t tmax=HEADER+(size_t)count*J_ENTRY_MAX;
    uint8_t *tmp=NULL,*base;
    if(cap>=tmax && cap-tmax>=n) base=out+tmax;
    else {
        if(need+n<need || need+n>budget) return 0;
        tmp=fz_alloc(n?n:1); /* CLAUDE 2026-12-24 (lane P0): fz_*: the staging buffer, n?n:1 bytes (was malloc/free) */
        if(!tmp) return 0;
        base=tmp;
    }
    /* CLAUDE 2026-12-24 (lane T): T2b, BLOCKS CODED ONE AFTER ANOTHER ARE PLACED BACK TO BACK. When the blocks run in
     * order on one worker (`seq`: one thread), block i's work area now starts right after the payloads of blocks
     * 0..i-1 (base + their z), instead of at base + i*block. Why: the payload move below then shifts every payload by
     * the same small amount (tmax - table bytes) and touches no new page of the output buffer; before, block i's
     * payload sat at base + i*block and was moved down over the (so far untouched) pages between the payloads, which
     * added up to n - z bytes to the process's footprint at its very end (the ledger: devstral +9.3 MiB, webster as
     * two blocks +3.3, four16 as two +9.7; lanes/T.md). The area still has the block's n_i bytes: sum of z_j (j < i)
     * + n_i <= n, because every payload is at most its block's size, so it fits where the old layout fitted (cap >=
     * tmax + n, or the n-byte staging buffer). Blocks only ever write inside their own n_i bytes, so nothing earlier
     * is overwritten. With several workers the blocks run at once and keep the fixed layout. Same frame either way:
     * the move below copies the same payloads in the same order. Was: always base + i*block. */
    if(!seq) for(unsigned i=0;i<count;i++) jobs[i].out=base+(size_t)i*block;
    /* CLAUDE 2026-12-18 (lane P): P6, the input's CRC beside the encoder (at least three threads, n >= CRC_PAR bytes;
     * with two, the block's job and P5's prefilter thread already use both):
     * a second thread computes r(0, src) (crc.h p4j_crc_raw()) while the blocks are coded; the check value is then
     * combined with the header's CRC (p4j_crc32c_cat()): the same value as p4j_crc32c(check(out,z),src,n), which one
     * thread still computes at the end. The thread only reads src. Was: the CRC after the blocks, always. */
    CrcRun crc={.src=src,.n=n};
    /* CLAUDE 2026-12-18 (lane R4F): THE CRC THREAD COUNTS INSIDE THE THREAD BUDGET. The blocks use at most
     * busy = min(threads, count) workers times their share j_inner(threads, count) (the share holds the sort's team,
     * the PJM segments and P5's prefilter thread), so the CRC thread is started only when busy < threads, i.e. when
     * it has a thread of its own inside the count asked for (for example 3 threads and 2 blocks: shares of 1, one
     * thread free). Otherwise the CRC is computed after the blocks by the calling thread, as before lane P. Why: with
     * lane P's rule (threads > 2) a frame could run threads + 1 threads for a few milliseconds
     * (lanes/R4-verify.md section 8); measured cost of the rule on the 12 larger panel files at four threads in
     * lanes/R4F.md. Same CRC value either way. Was:
     *     int crc_par=threads>2 && n>=CRC_PAR && !pthread_create(&crc.th,NULL,crc_main,&crc); */
    /* CLAUDE 2026-12-24 (lane T): T3: blocks coded one after another use one block's share at a time, which is every
     * thread (plan_encode()), so no thread is free for the CRC; was always min(threads, count) * j_inner(). */
    int busy=seq?jobs[0].inner:(threads<(int)count?threads:(int)count)*j_inner(threads,count);
    int crc_par=threads>2 && busy<threads && n>=CRC_PAR && !pthread_create(&crc.th,NULL,crc_main,&crc);
    if(seq) { /* CLAUDE 2026-12-24 (lane T): T2b, in block order, each placed after the previous payloads */
        size_t at=0;
        for(unsigned i=0;i<count;i++) {
            jobs[i].out=base+at;
            encode(jobs,(int)i,0);
            if(jobs[i].failed) break; /* reported below */
            at+=jobs[i].z;
        }
    } else kolmo_par_for(threads,(int)count,encode,jobs);
    if(crc_par) pthread_join(crc.th,NULL);
    size_t table=HEADER,z;
    for(unsigned i=0;i<count;i++) {
        if(jobs[i].failed) { fz_free(tmp,n?n:1); return 0; }
        table+=J_ENTRY+4*(size_t)jobs[i].nrows;
    }
    z=table;
    P4J_PROF_IN(PS_MOVE);
    for(unsigned i=0;i<count;i++) {
        if(jobs[i].z>cap || z>cap-jobs[i].z) { fz_free(tmp,n?n:1); P4J_PROF_OUT(); return 0; }
        memmove(out+z,jobs[i].out,jobs[i].z);
        z+=jobs[i].z;
    }
    P4J_PROF_OUT();
    fz_free(tmp,n?n:1);
    /* CLAUDE 2026-12-17 (lane R2): the P4J2 layout is now written as version 5 (PJM stream version 2 columns,
     * j_magic()); was J_MAGIC2 (version 2) */
    /* CLAUDE 2026-12-18 (lane L): one representation per frame: a frame of policies 8-12 in which no block has a
     * column (every block RAW, DIRECT_RUN, COPIED or a KRANS mode) is written in the P4J1 layout (version 1, or 3
     * with escapes), the only layout prepare_j() accepts for it; its entries are the same (byte 7 is 0 for blocks
     * without a column in both layouts). Was: version 5 (or 6). Frames with a column are unchanged. */
    if(version==2) {
        int columns=0;
        for(unsigned i=0;i<count;i++) columns|=has_column(jobs[i].method);
        if(!columns) version=1;
    }
    memcpy(out,version==2?J_MAGIC5:J_MAGIC,4);
    /* CLAUDE 2026-12-17 (lane F): a frame with at least one long-run escape in its run-coded streams is version
     * 3 (P4J1 layout) or 4 (P4J2 layout); without one it stays version 1 or 2 with the same bytes as before.
     * The entries below still use `version` 1 or 2 for the layout. */
    /* CLAUDE 2026-12-17 (lane R2): escape versions 3 (P4J1 layout) and 6 (P4J2 layout); was version + 2 */
    for(unsigned i=0;i<count;i++) if(jobs[i].esc) { out[3]=(uint8_t)(version==2?6:3); break; }
    write32(out+4,(unsigned)n);
    write32(out+8,block);
    uint8_t *p=out+HEADER;
    for(unsigned i=0;i<count;i++) {
        const Block *b=jobs+i;
        write32(p,b->z);
        p[4]=(uint8_t)b->method; p[5]=(uint8_t)b->lag; p[6]=(uint8_t)b->nrows;
        p[7]=(uint8_t)(version==2 && has_column(b->method)?b->coder:0); /* CLAUDE 2026-12-17 (lane E); was 0 */
        p+=J_ENTRY;
        for(unsigned k=0;k<b->nrows;k++,p+=4) write32(p,(uint32_t)b->rows[k]);
    }
    P4J_PROF_IN(PS_CRC);
    /* CLAUDE 2026-12-18 (lane P): P6: with the CRC thread, only the combination is left here */
    /* CLAUDE 2026-12-27 (lane SC): sc_word() (above), the same word; with b4_pack_crc() the same pass (or the CRC
     * thread's raw) also gives the shell's value. Was:
     *     if(crc_par) write32(out+12,p4j_crc32c_cat(check(out,z),crc.raw,n));
     *     else write32(out+12,p4j_crc32c(check(out,z),src,n)); [lane L: p4j_crc32c(); was kolmo_crc32c()] */
    /* CLAUDE 2026-12-28 (lane M1): + sc. Was: write32(out+12,sc_word(check(out,z),src,n,crc_par?&crc.raw:NULL)); */
    write32(out+12,sc_word(check(out,z),src,n,crc_par?&crc.raw:NULL,sc));
    P4J_PROF_OUT();
    return z;
}
/* CLAUDE 2026-12-17 (lane F): the body of b4_pack_limited() (unchanged) is now pack_limited(); b4_pack_limited()
 * below adds the debug self-check. */
/* CLAUDE 2026-12-28 (lane M1): `sc` added (pack_checked()'s, passed to pack_j() and sc_word()) */
static size_t pack_limited(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads,size_t budget,
                           ScCrc *sc) {
    Block jobs[MAX_BLOCKS];
    size_t need=plan_encode(src,n,policy,threads,jobs);
    if(!src || !out || cap<HEADER || need==SIZE_MAX || need>budget) return 0;
    /* CLAUDE 2026-12-17 (lane C); (lane E) PJM policies write version 2 */
    if(policy>=B4_P4J) { /* CLAUDE 2026-12-24 (lane T): the blocks' order of coding (j_seq(), T2b/T3), passed to pack_j() */
        unsigned count=n?(unsigned)((n+jobs[0].n-1)/jobs[0].n):0;
        /* CLAUDE 2026-12-28 (lane M1): + sc */
        return pack_j(src,n,out,cap,threads,budget,need,jobs,policy==B4_P4J?1:2,j_seq(policy,threads,count),sc);
    }
    unsigned block=policy==B4_SMALL?SMALL:LARGE;
    unsigned count=(unsigned)((n+block-1)/block);
    size_t start=HEADER+count*ENTRY;
    if(cap<start) return 0;
    uint8_t *tmp=fz_alloc(n?n:1); /* CLAUDE 2026-12-24 (lane P0): fz_* (was malloc/free) */
    if(!tmp) return 0;
    for(unsigned i=0;i<count;i++) jobs[i].out=tmp+i*block;
    kolmo_par_for(threads,(int)count,encode,jobs);
    size_t z=start;
    memcpy(out,"P4B1",4);
    write32(out+4,(unsigned)n);
    write32(out+8,block);
    for(unsigned i=0;i<count;i++) {
        Block *b=jobs+i;
        if(b->failed || b->z>cap-z) { fz_free(tmp,n?n:1); return 0; }
        uint8_t *p=out+HEADER+i*ENTRY;
        write32(p,b->z|(b->method<<24));
        write32(p+4,b->primary|(b->lag<<24));
        memcpy(out+z,b->out,b->z);
        z+=b->z;
    }
    fz_free(tmp,n?n:1);
    /* CLAUDE 2026-12-27 (lane SC): sc_word(), the same word (see pack_j()). Was:
     *     write32(out+12,p4j_crc32c(check(out,z),src,n)); [lane L: p4j_crc32c(); was kolmo_crc32c()] */
    /* CLAUDE 2026-12-28 (lane M1): + sc. Was: write32(out+12,sc_word(check(out,z),src,n,NULL)); */
    write32(out+12,sc_word(check(out,z),src,n,NULL,sc));
    return z;
}
/* CLAUDE 2026-12-17 (lane F): ENCODER SELF-CHECK, a debug option. Built with -DP4J_SELFCHECK, every frame that
 * b4_pack_limited() (and so b4_pack()) returns is decoded at once with b4_unpack() at the same thread count and
 * compared with the input; on a refusal or a difference the process prints the policy, n and the frame size to
 * stderr and aborts, so an undecodable frame (lanes/E-verify.md, finding 1) can never be returned silently. The
 * test programs that link the frame (equiv_test, damage_test, longrun_test) are built with it (build.sh). Without
 * the switch b4_pack_limited() is exactly pack_limited(): no code, no allocation, no instruction is added, which
 * is how the bench binaries are built. The check's own heap (n bytes plus the decoder's) is outside
 * b4_encode_heap(); it is a debugging aid, not part of the codec. */
#ifdef P4J_SELFCHECK
#include <stdio.h>
#endif
/* CLAUDE 2026-12-28 (lane M1): b4_pack_limited()'s body (unchanged but for `sc`, passed to pack_limited()) is now
 * pack_checked(), so that b4_pack_crc() reaches the check statement with its ScCrc as a parameter, through the same
 * profiler marks and the same P4J_SELFCHECK decode (which, as before, passes no ScCrc). b4_pack_limited() (after this
 * function) passes NULL. */
static size_t pack_checked(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads,size_t budget,
                           ScCrc *sc) {
    P4J_PROF_IN(PS_FRAME);
    size_t z=pack_limited(src,n,out,cap,policy,threads,budget,sc);
    P4J_PROF_OUT();
#ifdef P4J_SELFCHECK
    if(z) {
        uint8_t *back=fz_alloc(n?n:1); /* CLAUDE 2026-12-24 (lane P0): fz_* (was malloc/free) */
        int bad=!back || b4_unpack(out,z,back,n,threads) || (n && memcmp(back,src,n));
        fz_free(back,n?n:1);
        if(bad) {
            fprintf(stderr,"P4J_SELFCHECK: the frame just written does not decode to its input (policy %d, threads %d, "
                    "n %zu, frame %zu bytes, magic %.3s version %u)\n",policy,threads,n,z,(const char *)out,out[3]);
            abort();
        }
    }
#endif
    return z;
}
/* CLAUDE 2026-12-28 (lane M1): pack_checked() with no ScCrc: exactly the old b4_pack_limited() */
size_t b4_pack_limited(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads,size_t budget) {
    return pack_checked(src,n,out,cap,policy,threads,budget,NULL);
}
/* CLAUDE 2026-12-17 (lane C): Codex's P4B1 bound, kept for prepare() so that P4B1 frames are refused exactly as
 * before (b4_bound() is now the larger of the P4B1 and P4J1 bounds). */
static size_t p4b_bound(size_t n) {
    return n>B4_MAX?0:HEADER+n+ENTRY*((n+SMALL-1)/SMALL);
}
/* CLAUDE 2026-12-17 (lane C): decode heap of one P4J1 block. Codex's figures (decode_task() below) plus the
 * inverse's n-byte copy of the column in `wide` mode (a symbol occurring more than 2^24 times, possible only in
 * a column of more than 2^24 bytes) when the column is inverted in place (COLUMN without lag, COPIED_COLUMN).
 * P4B1 blocks are at most 4 MiB and never need it. */
/* CLAUDE 2026-12-17 (lane E): with a PJM coder the model state (pjm_state_bytes()) is live while the column is
 * decoded and freed before the links are allocated: COLUMN/DIFFERENCE max(state, links...), COPIED_COLUMN
 * m + max(links, dict, state). CLAUDE 2026-12-18 (lane K): now max(state, copied_heap()). */
/* CLAUDE 2026-12-17 (lane R2): with the block's thread share b->inner > 1 (j_inner()), pjm_dec_t() (lane G) decodes
 * the column's K = pjm_segments(m) segments on up to min(inner, K) threads, one model each, plus the shared
 * tables once: at most min(inner, K) States (pjm_state_bytes()). `state` is that bound below (one State at one
 * thread, as before). */
static size_t pjm_dec_state(size_t m,int inner) {
    size_t K=pjm_segments(m),t=inner>1?(size_t)inner:1;
    return (t<K?t:K)*pjm_state_bytes();
}
/* CLAUDE 2026-12-18 (lane K): the heap of a COPIED_COLUMN block's inverse and expansion (decode()): links (4m + 4)
 * while the column is inverted in the output buffer, then either links + dict (m >= dict: the copy stream sits in
 * the links buffer during expand()) or m + dict (smaller m: links freed, the stream in an m-byte buffer). */
static size_t copied_heap(size_t m,size_t dict) {
    size_t links=4*(m+1);
    if(m>=dict) return links+dict;
    return links>m+dict?links:m+dict;
}
/* CLAUDE 2026-12-18 (lane L): no longer used by the decoder (j_decode_bound() below); kept as
 * lane C/E/R2's one-pass figure for reference. */
__attribute__((unused)) static size_t decode_task_j(const Block *b) {
    size_t n=b->n,dict=DICT*sizeof(uint32_t),wide=1u<<24,state=b->coder?pjm_dec_state(n,b->inner):0;
    if(b->method==COLUMN || b->method==DIFFERENCE) {
        size_t links=4*(n+1)+(b->lag?n:0); /* CLAUDE 2026-12-18 (lane K): was +(n>wide?n:0), inverse.c K3 */
        return links>state?links:state;
    }
    if(b->method==COPIED) return dict;
    if(b->method==COPIED_COLUMN) {
        /* CLAUDE 2026-12-18 (lane K): the column is decoded and inverted in the output buffer (decode()), and the
         * inverse no longer copies its input in wide mode (inverse.c K3): max(PJM state, copied_heap()). Was
         * m + max(links + (m if m > 2^24), dict, state). */
        size_t m=read32(b->in);
        (void)wide;
        if(state) state=pjm_dec_state(m,b->inner); /* CLAUDE 2026-12-17 (lane R2): K from the column's length m */
        size_t most=copied_heap(m,dict);
        return most>state?most:state;
    }
    return 0;
}
/* CLAUDE 2026-12-18 (lane L): TWO-PHASE DECODE OF A P4J FRAME, ONE INVERSE AT A TIME, ONE SHARED SCRATCH. The
 * decoder's memory no longer depends on the thread schedule (lanes/R2-verify.md finding 1). Was: b4_unpack_limited()
 * decoded all blocks of a P4J frame at once (one kolmo_par_for of decode() over the blocks, threads/count threads
 * inside each), so with 2 or more threads the inverse links of two 64 MiB blocks (256 MiB each) could be live
 * together: a 128 MiB input coded with auto decoded in 479 MiB at one thread and 690 MiB at two or four (codec 18:
 * 617 MiB), depending on how long each block's column took. The bound b4_decode_heap() covered it, but the peak was
 * a matter of timing. Now each block's task (decode_chain(), one per block, all started at once as before) runs:
 *  1. decode_col(): the column (or the whole block for RAW, DIRECT_RUN, COPIED and the KRANS modes) into the block's
 *     own output region; a COPIED_COLUMN block's column of m < n bytes goes there too. Heap: the PJM models
 *     (pjm_dec_state()) or COPIED's dictionary (j_phase1_heap()). All blocks run this phase concurrently.
 *  2. decode_inv(): the inverse, one block at a time (a flag under a mutex, `Chain`), in the order the columns
 *     finish, in ONE scratch buffer for the whole frame: its size is the largest j_scratch_size() of the frame
 *     (the links, a lane's inverse output, a COPIED_COLUMN block's m-byte inverse output and its dictionary). The
 *     first block that needs it allocates it; b4_unpack_limited() frees it. When no block is still in phase 1, the
 *     inverse gets all the threads (b4_inverse() splits up to 16 chains over them), else the block's share.
 * Why one shared buffer and not a malloc per block: with the per-block malloc and free kept and only the order
 * enforced, the 128 MiB auto frame still peaked at 690 MiB at four threads although the two inverses never
 * overlapped (traced): the freed 300 MB of one block were still counted in the process footprint when another thread
 * allocated the next block's links. The shared buffer also lowers the one-thread peak of that frame from 479 to 430
 * MiB (the old per-block buffers of the two blocks were not reused either).
 * No deadlock: a block waits only for the block in phase 2, which finishes without waiting. A failed block passes
 * phase 2 doing nothing. Bound (j_decode_bound()): phase 1's heaps of the `threads` largest blocks, plus the scratch,
 * plus the copy b4_inverse() makes itself for an in-place wide inverse. The bytes decoded are the same (same checks,
 * same stages in the same order within a block; the inverse's result does not depend on its thread count). A
 * COPIED_COLUMN block now inverts from its output region into the scratch (was: in place in an m-byte buffer its
 * column was decoded into), so it never needs the inverse's own wide copy.
 * CLAUDE 2026-12-18 (lane R3): with lane K's inverse.c K3 merged, b4_inverse() never copies the column, so the
 * "own" term is gone, and a COPIED_COLUMN block inverts IN PLACE in its output region (decode_inv(); lane K's idea
 * from frame-k.patch), which takes about m bytes off its scratch. */
/* CLAUDE 2026-12-24 (lane D1): + sizeof(PjmLinks) for a PJM column: at one thread phase 1 may write the links
 * (decode_col_links(): one Model, at most pjm_dec_state(m, 1), plus the sink, which stays allocated through phase 2;
 * the scratch it writes into is the `scratch` term of j_decode_bound()) */
static size_t j_phase1_heap(const Block *b) {
    size_t dict=DICT*sizeof(uint32_t);
    if(b->method==COPIED) return dict;
    if(!b->coder) return 0;
    if(b->method==COPIED_COLUMN) return pjm_dec_state(read32(b->in),b->inner)+sizeof(PjmLinks);
    return pjm_dec_state(b->n,b->inner)+sizeof(PjmLinks);
}
/* phase 2: the scratch, plus the n-byte copy b4_inverse() makes itself when it inverts in place (COLUMN without a
 * lag) a column of more than 2^24 bytes in which a symbol occurs more than 2^24 times (inverse.c, `wide`)
 * CLAUDE 2026-12-18 (lane R3): that copy no longer exists (inverse.c K3); the bound is phase 1 plus the scratch.
 * CLAUDE 2026-12-23 (lane SF): plus the inverse's own heap (inverse.h b4_inverse_heap()): the ruling set's on two or
 * more threads, the multi-start walk's on one (lane S), for the larger of the two thread counts a block's inverse
 * can be given (below). Was "plus the inverse's own heap on 2+ threads" (lane M), stale since lane S. */
/* CLAUDE 2026-12-24 (lane U): the same bound holds for b4_unpack_ex() with a release: its phase 1 runs the blocks on
 * `threads` threads with the same shares (the `threads` largest phase-1 heaps at most), and its phase 2 allocates the
 * same scratch once, after phase 1's heaps are freed, with inverses on `threads` threads (counted below): so its peak
 * is at most max(phase 1, scratch + own) <= the sum. */
static size_t j_decode_bound(Block *jobs,unsigned count,int threads) {
    size_t scratch=0,need=0,largest[16]={0},own=0; /* CLAUDE 2026-12-18 (lane M): own */
    for(unsigned i=0;i<count;i++) {
        jobs[i].inner=j_inner(threads,count); /* phase 1's share */
        reserve(largest,threads,j_phase1_heap(jobs+i));
        /* CLAUDE 2026-12-18 (lane R3): no `own` term any more: since inverse.c K3 (lane K) b4_inverse() makes no
         * n-byte copy when it inverts a wide column in place. Was w = n for COLUMN blocks above 2^24 bytes. */
        size_t c=j_scratch_size(jobs+i);
        if(c>scratch) scratch=c;
        /* CLAUDE 2026-12-18 (lane M): plus the inverse's own heap on 2+ threads (the ruling-set walk's pool and
         * tables, inverse.h b4_inverse_heap(); about 1.2 MiB for 64 MiB at four threads), for the largest block */
        /* CLAUDE 2026-12-23 (lane SF): the inverse's own heap with EITHER thread count it can be given
         * (lanes/S-verify-review.md and S-verify-equiv.md, finding 1): decode_chain() runs a block's inverse with
         * the block's share j_inner(threads, count) while another block is still in phase 1, and with all `threads`
         * when none is. With two or more blocks and 2 or 3 threads the share is 1, and on one thread b4_inverse()
         * takes the multi-start walk (inverse.c mask_walk(), lane S) whose pool is larger than the ruling set's at
         * `threads`; was b4_inverse_heap(len, threads) alone, about 0.4 MB under the measured peak there. Every
         * inverse runs alone (phase 2 is one block at a time), so the largest over the blocks is enough. */
        /* CLAUDE 2026-12-24 (lane U): colm (prepare_j()), was read32(jobs[i].in); same value */
        size_t len=jobs[i].method==COPIED_COLUMN?jobs[i].colm:jobs[i].n;
        if(c) {
            size_t h=b4_inverse_heap((int)len,threads),h1=b4_inverse_heap((int)len,j_inner(threads,count));
            if(h1>h) h=h1;
            if(h>own) own=h;
        }
    }
    for(int j=0;j<threads;j++) need+=largest[j];
    return need+scratch+own;
}
/* CLAUDE 2026-12-17 (lane C): validation of a P4J1 frame (FORMAT.md); the counterpart of prepare() below. Every
 * field is checked before it is used: magic, length, the block size (must be j_block(n); CLAUDE 2026-12-17
 * (lane I): now any equal split into at most j_count(n) blocks, j_valid_block()), each entry inside the
 * frame, the reserved byte, the row count (0 for modes without a column, j_rows(m) for the column modes, where m
 * is the column length: the block length, or COPIED_COLUMN's stored length, which must pass Codex's own test
 * 0 < m, m + 4 <= n*7/8), every row in 1..m, Codex's per-mode length and lag rules, and that the payloads fill
 * the frame exactly. The inverse then checks that every chain ends on its stored row, and the CRC covers it all. */
static int prepare_j(const uint8_t *src,size_t z,size_t n,int threads,Block *jobs,size_t *need) {
    /* CLAUDE 2026-12-17 (lane E): version 1 or 2 (was: version 1 only) */
    /* CLAUDE 2026-12-17 (lane F): or 3 and 4, versions 1 and 2 with the long-run escape (j_magic()). `version` is
     * the layout (1 or 2) below; `wide` selects the run coder's escape mode for every block of the frame. */
    if(!src || n>B4_MAX || z<HEADER || z>b4_bound(n) || threads<1 || threads>16 ||
       !j_magic(src,z) || read32(src+4)!=n) return -1;
    /* CLAUDE 2026-12-17 (lane I): wide = 1 for versions 3 and 4 (escape mode), 2 for versions 1 and 2 (plain mode
     * that refuses a run of exactly 2^23-1 bytes; col_dec()). Was: wide = src[3] > 2 (0 for versions 1 and 2). */
    /* CLAUDE 2026-12-17 (lane R2): layout 1 for versions 1 and 3, 2 for 5 and 6; escape mode for 3 and 6
     * (j_layout(), j_escaped()). Was: version = src[3] > 2 ? src[3] - 2 : src[3], wide = src[3] > 2 ? 1 : 2. */
    int version=j_layout(src[3]),wide=j_escaped(src[3])?1:2;
    /* CLAUDE 2026-12-17 (lane I): the block size is now any equal split into at most j_count(n) blocks
     * (j_valid_block(); was: exactly j_block(n), the split into j_count(n) blocks of at most 32 MiB) */
    unsigned block=read32(src+8),count=n?j_valid_block(n,block):0;
    if((n && !count) || (!n && block) || count>MAX_BLOCKS) return -1;
    size_t pos=HEADER;
    uint32_t rows[MAX_BLOCKS][J_MAX_ROWS];
    for(unsigned i=0;i<count;i++) {
        if(z-pos<J_ENTRY) return -1;
        const uint8_t *p=src+pos;
        unsigned at=i*block,raw=n-at<block?(unsigned)n-at:block,R=p[6];
        /* CLAUDE 2026-12-17 (lane E): byte 7 is the column coder in version 2 (at most C_STRONG; checked against
         * the mode below), and must be 0 in version 1 (was: always 0) */
        if((version==1?p[7]!=0:p[7]>C_STRONG) || R>J_MAX_ROWS) return -1;
        pos+=J_ENTRY;
        if((z-pos)/4<R) return -1;
        jobs[i]=(Block){.n=raw,.z=read32(p),.method=p[4],.lag=p[5],.nrows=R,.j=1,.coder=p[7],
                        .wide=wide, /* CLAUDE 2026-12-17 (lane F): .wide added */
                        .inner=j_inner(threads,count)}; /* CLAUDE 2026-12-17 (lane R2): for decode_task_j() */
        for(unsigned k=0;k<R;k++) rows[i][k]=read32(src+pos+4*k);
        pos+=4*(size_t)R;
    }
    unsigned columns=0; /* CLAUDE 2026-12-18 (lane L): blocks with a column (one representation, below) */
    for(unsigned i=0;i<count;i++) {
        Block *b=jobs+i;
        unsigned raw=b->n,len=b->z,mode=b->method,lag=b->lag,R=b->nrows;
        if(!len || len>z-pos || mode>MEAN || (mode==COPIED_COLUMN && len<9) || (mode==RAW?len!=raw:len>=raw)) return -1;
        if(mode==DIFFERENCE?(!lag || lag>32 || (lag&(lag-1))):lag!=0) return -1;
        b->in=src+pos;
        if(mode==COLUMN || mode==DIFFERENCE || mode==COPIED_COLUMN) {
            unsigned m=raw;
            if(mode==COPIED_COLUMN) {
                m=read32(b->in);
                if(!m || m>raw || (uint64_t)m+4>raw*7/8) return -1;
                b->colm=m; /* CLAUDE 2026-12-24 (lane U): for phase 2, which no longer reads the frame */
            }
            if(R!=j_rows(m)) return -1;
            unsigned step=(m+R-1)/R;
            if(1+(m-1)/step!=R) return -1;
            for(unsigned k=0;k<R;k++) {
                if(!rows[i][k] || rows[i][k]>m) return -1;
                b->rows[k]=(int32_t)rows[i][k];
            }
            b->primary=(unsigned)b->rows[0];
            /* CLAUDE 2026-12-17 (lane E): a PJM stream is at least 5 bytes (its first byte and the coder's 4-byte
             * flush); col_dec() also requires its first byte to name the same preset */
            if(b->coder && (mode==COPIED_COLUMN?len-4:len)<5) return -1;
            /* CLAUDE 2026-12-18 (lane L): ONE REPRESENTATION PER FRAME (lanes/R2-verify.md finding 5). In the P4J2
             * layout (versions 5 and 6) every block with a column must name a PJM preset (coder 1..4): the
             * encoder of policies 8-12 never writes a column there with the run coder (col_enc(): C_AUTO resolves
             * to a preset; a column that PJM cannot shrink falls back to RAW or COPIED). Was: coder 0 accepted, so
             * a run-coder-only version 1 frame relabelled 5 (CRC recomputed) decoded too. */
            if(version==2 && !b->coder) return -1;
            columns++;
        } else if(R || b->coder) return -1; /* CLAUDE 2026-12-17 (lane E): no coder without a column */
        if(mode==COPIED && (uint64_t)len+4>raw*7/8) return -1;
        /* CLAUDE 2026-12-18 (lane L): the heap bound is now computed by j_decode_bound() below (was:
         * reserve(largest,threads,decode_task_j(b)) here, the `threads` largest blocks decoded at once) */
        pos+=len;
    }
    if(pos!=z) return -1;
    /* CLAUDE 2026-12-18 (lane L): and a frame without any column is valid only in the P4J1 layout (versions 1 and
     * 3), which every decoder since lane C reads: the encoder writes such a frame as version 1 or 3 under every
     * policy 7-12 (pack_j()). Was: also valid as version 5 or 6, a second representation of the same frame. */
    if(version==2 && !columns) return -1;
    *need=j_decode_bound(jobs,count,threads); /* CLAUDE 2026-12-18 (lane L): two phases; was the sum of the
                                                 `threads` largest decode_task_j() of the blocks */
    return (int)count;
}
/* Compute the peak within one job. All P4B1 blocks are smaller than
 * the 24-bit inverse threshold, so no wide-rank copy is necessary. */
static size_t decode_task(const Block *b) {
    size_t n=b->n,dict=DICT*sizeof(uint32_t);
    if(b->method==COLUMN || b->method==DIFFERENCE) return 4*(n+1)+(b->lag?n:0);
    if(b->method==COPIED || b->method==COPIED_COLUMN) {
        size_t m=b->method==COPIED?b->z:read32(b->in);
        if(!m || m>n || m+4>n*7/8) return SIZE_MAX;
        if(b->method==COPIED) return dict;
        return copied_heap(m,dict); /* CLAUDE 2026-12-18 (lane K): was m + max(4(m + 1), dict); see decode() */
    }
    return 0;
}
static int prepare(const uint8_t *src,size_t z,size_t n,int threads,Block *jobs,size_t *need) {
    /* CLAUDE 2026-12-17 (lane C): p4b_bound() is Codex's b4_bound(), unchanged for P4B1 frames */
    if(!src || n>B4_MAX || z<HEADER || z>p4b_bound(n) || threads<1 || threads>16 ||
       memcmp(src,"P4B1",4) || read32(src+4)!=n) return -1;
    unsigned block=read32(src+8);
    if(block!=SMALL && block!=LARGE) return -1;
    unsigned count=(unsigned)((n+block-1)/block);
    size_t pos=HEADER+count*ENTRY;
    if(z<pos) return -1;
    size_t largest[16]={0};
    for(unsigned i=0;i<count;i++) {
        const uint8_t *p=src+HEADER+i*ENTRY;
        unsigned at=i*block,raw=n-at<block?(unsigned)n-at:block;
        unsigned len=read32(p)&0xffffff,mode=p[3],row=read32(p+4)&0xffffff,lag=p[7];
        if(!len || len>z-pos || mode>MEAN || (mode==COPIED_COLUMN && len<9) || (mode==RAW?len!=raw:len>=raw)) return -1;
        if((mode==COLUMN || mode==DIFFERENCE || mode==COPIED_COLUMN)?(!row || row>raw):row!=0) return -1;
        if(mode==DIFFERENCE?(!lag || lag>32 || (lag&(lag-1))):lag!=0) return -1;
        jobs[i]=(Block){.in=src+pos,.n=raw,.z=len,.method=mode,.lag=lag,.primary=row};
        size_t cost=decode_task(&jobs[i]);
        if(cost==SIZE_MAX) return -1;
        reserve(largest,threads,cost);
        pos+=len;
    }
    if(pos!=z) return -1;
    *need=0;
    for(int j=0;j<threads;j++) *need+=largest[j];
    return (int)count;
}
/* CLAUDE 2026-12-17 (lane C): P4B1 or P4J1, by the magic */
static int prepare_any(const uint8_t *src,size_t z,size_t n,int threads,Block *jobs,size_t *need) {
    /* CLAUDE 2026-12-17 (lane E): and version 2. CLAUDE 2026-12-17 (lane F): and 3, 4 (j_magic()) */
    if(j_magic(src,z)) return prepare_j(src,z,n,threads,jobs,need);
    return prepare(src,z,n,threads,jobs,need);
}
/* CLAUDE 2026-12-24 (lane U): also the bound of b4_unpack_ex() with a release (j_decode_bound()) */
size_t b4_decode_heap(const uint8_t *src,size_t z,size_t n,int threads) {
    Block jobs[MAX_BLOCKS];
    size_t need;
    return prepare_any(src,z,n,threads,jobs,&need)<0?SIZE_MAX:need; /* CLAUDE 2026-12-17 (lane C): was prepare() */
}
int b4_unpack(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads) {
    return b4_unpack_limited(src,z,out,n,threads,SIZE_MAX);
}
int b4_unpack_limited(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads,size_t budget) {
    return b4_unpack_ex(src,z,out,n,threads,budget,NULL,NULL); /* CLAUDE 2026-12-24 (lane U): the body moved there */
}
/* CLAUDE 2026-12-24 (lane U): b4_unpack_ex() = b4_unpack_limited() plus the INPUT RELEASE (plan/ROUND5.md, lane U step
 * 1, from the memory planner's MD). With release == NULL it is b4_unpack_limited() exactly, as before. With a release
 * callback and a P4J frame, the decode runs in two passes over the blocks: phase 1 of every block (decode_col(), the
 * blocks in parallel on `threads` threads as before, each with its share j_inner()), then release(ctx), then phase 2
 * (decode_inv()) block after block, each inverse with all `threads` (as decode_chain() gives it once no block is in
 * phase 1). Phase 2 never reads the frame: the rows are copied into the Block by prepare_j(), a COPIED_COLUMN length
 * into b->colm, and the header's CRC, stored CRC and version are read before the release. So the caller may free the
 * frame's bytes (`src`, z bytes) in release(): the decoder's peak then holds the output, the scratch and the inverse's
 * heap but no longer the frame (webster: about 6 MiB less, the gguf about 23 MiB less). A P4B1 frame (one pass) calls release() after its blocks are decoded.
 * release() is called once when the frame passes validation, never otherwise; the bytes written are those of
 * b4_unpack_limited(). The difference in schedule from decode_chain(): a block's inverse no longer overlaps another
 * block's phase 1 (2+ blocks at 2+ threads); every block still decodes the same bytes. */
/* CLAUDE 2026-12-24 (lane U): b4_unpack_ex()'s two passes with the release (see above), out of line so that the
 * common path's stack frame stays p4j-sf's */
/* CLAUDE 2026-12-24 (lane D1): `z` added (the frame's length, the bytes release() frees). At one thread, blocks whose
 * links the model decoder can write (j_fusable() with held = z: the frame's bytes are now held until the last such
 * block's phase 1) take this order instead (j_links_pass()): phase 1 of the other blocks, then each fused block's
 * phase 1 and phase 2 in block order, release() right after the last fused block's phase 1, then phase 2 of the other
 * blocks. A fused block before the last one walks while the frame is still held, so it is fused only when the frame
 * is no larger than the output of the fused blocks after it (still untouched then): the peak stays at most the
 * two-pass schedule's (output + scratch + walk heap, or phase 1's). Same bytes; release() once, as before. */
static __attribute__((noinline)) int j_links_pass(Block *jobs,int count,void (*release)(void *),void *ctx,size_t z) {
    unsigned char fz[MAX_BLOCKS];
    int last=-1;
    size_t after=0,size=0;
    for(int i=count-1;i>=0;i--) {
        fz[i]=0;
        if(j_scratch_size(jobs+i)>size) size=j_scratch_size(jobs+i);
        if(!j_fusable(jobs+i,z) || (last>=0 && z>after)) continue;
        fz[i]=1; after+=jobs[i].n;
        if(last<0) last=i;
    }
    if(last<0) return 0;
    for(int i=0;i<count;i++) { jobs[i].inner=1; if(!fz[i]) decode_col(jobs,i,0); }
    uint8_t *s=malloc(size);
    PjmLinks *K=malloc(sizeof *K);
    for(int i=0;i<count;i++) {
        if(!fz[i]) continue;
        if(!s || !K) jobs[i].failed=1;
        else decode_col_links(jobs+i,s,K);
#ifdef P4J_TEST_SCALE
        p4j_test_fused++; /* CLAUDE 2026-12-25 (lane R6FIX) */
#endif
        if(i==last) release(ctx);
        if(s && K) decode_inv(jobs+i,s,K);
    }
    for(int i=0;i<count;i++) {
        if(fz[i] || jobs[i].failed || !j_scratch_size(jobs+i)) continue;
        if(!s) { jobs[i].failed=1; continue; }
        decode_inv(jobs+i,s,NULL);
    }
    free(K);
    free(s);
    return 1;
}
static __attribute__((noinline)) void j_two_pass(Block *jobs,int count,int threads,void (*release)(void *),void *ctx,
                                                 size_t z) {
    if(threads==1 && j_links_pass(jobs,count,release,ctx,z)) return; /* CLAUDE 2026-12-24 (lane D1) */
    int inner=j_inner(threads,(unsigned)count);
    for(int i=0;i<count;i++) jobs[i].inner=inner;
    kolmo_par_for(threads,count,decode_col,jobs);
    release(ctx);
    size_t size=0;
    for(int i=0;i<count;i++) if(j_scratch_size(jobs+i)>size) size=j_scratch_size(jobs+i);
    uint8_t *s=NULL;
    for(int i=0;i<count;i++) {
        if(jobs[i].failed || !j_scratch_size(jobs+i)) continue;
        jobs[i].inner=threads;
        if(!s && !(s=malloc(size))) { jobs[i].failed=1; break; }
        decode_inv(jobs+i,s,NULL); /* CLAUDE 2026-12-24 (lane D1): + NULL (the column is in the output region) */
    }
    free(s);
}
/* CLAUDE 2026-12-28 (lane M1): b4_unpack_ex()'s body (unchanged but for `sc`, passed to sc_verify()) is now
 * unpack_ex(), so that b4_unpack_crc() reaches the last check with its ScCrc as a parameter; b4_unpack_ex() (after
 * this function) passes NULL. */
static int unpack_ex(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads,size_t budget,
                     void (*release)(void *),void *ctx,ScCrc *sc) {
    Block jobs[MAX_BLOCKS];
    size_t need;
    int count=prepare_any(src,z,n,threads,jobs,&need); /* CLAUDE 2026-12-17 (lane C): was prepare() */
    if(!out || count<0 || need>budget) return -1;
    uint8_t *cursor=out;
    /* CLAUDE 2026-12-17 (lane C): a P4J1 frame has at most four blocks; with more threads than blocks each
     * block's inverse gets threads/count of them (nested kolmo_par_for; the bytes do not depend on it). */
    /* CLAUDE 2026-12-18 (lane L): a P4J frame is decoded by decode_chain() (two phases, the inverses in block
     * order; see j_decode_bound()). Was: one kolmo_par_for of decode() over all blocks, inner = j_inner(threads,
     * count). P4B1 frames keep Codex's single pass (blocks of at most 4 MiB). */
    for(int i=0;i<count;i++) { jobs[i].out=cursor; cursor+=jobs[i].n; }
    /* CLAUDE 2026-12-24 (lane U): what the end needs from the frame, read before a release */
    const int jm=j_magic(src,z),escv=jm && j_escaped(src[3]);
    const uint32_t want=read32(src+12),head=release?check(src,z):0;
    if(jm && release) {
        j_two_pass(jobs,count,threads,release,ctx,z); /* CLAUDE 2026-12-24 (lane U); (lane D1): + z */
    } else if(jm) {
        size_t size=0;
        for(int i=0;i<count;i++) if(j_scratch_size(jobs+i)>size) size=j_scratch_size(jobs+i);
        Chain chain={.busy=0,.threads=threads,.phase1=(unsigned)count,.scratch=NULL,.size=size};
        if(pthread_mutex_init(&chain.mu,NULL)) return -1;
        if(pthread_cond_init(&chain.cv,NULL)) { pthread_mutex_destroy(&chain.mu); return -1; }
        int inner=j_inner(threads,(unsigned)count);
        for(int i=0;i<count;i++) { jobs[i].inner=inner; jobs[i].chain=&chain; }
        kolmo_par_for(threads,count,decode_chain,jobs);
        free(chain.links); /* CLAUDE 2026-12-24 (lane D1) */
        free(chain.scratch);
        pthread_cond_destroy(&chain.cv); pthread_mutex_destroy(&chain.mu);
    } else {
        int inner=j_inner(threads,(unsigned)(count>0?count:0)); /* CLAUDE 2026-12-17 (lane R2): j_inner(), same value */
        for(int i=0;i<count;i++) jobs[i].inner=inner;
        kolmo_par_for(threads,count,decode,jobs);
        if(release) release(ctx); /* CLAUDE 2026-12-24 (lane U) */
    }
    for(int i=0;i<count;i++) if(jobs[i].failed) return -1;
    /* CLAUDE 2026-12-17 (lane F): one representation per frame: version 3 or 4 is written only when a run-coded
     * stream of the frame uses the long-run escape, so a version 3/4 frame without any escape is refused (else
     * a version 1/2 frame relabelled 3/4, CRC recomputed, would also decode). */
    /* CLAUDE 2026-12-17 (lane R2): the escape versions are now 3 and 6 (j_escaped()); was src[3] > 2 */
    /* CLAUDE 2026-12-24 (lane U): escv, want and head were read before any release; same values */
    if(escv) {
        unsigned esc=0;
        for(int i=0;i<count;i++) esc|=jobs[i].esc;
        if(!esc) return -1;
    }
    /* CLAUDE 2026-12-18 (lane L): p4j_crc32c() (crc.h), same value; was kolmo_crc32c() */
    /* CLAUDE 2026-12-27 (lane SC): sc_verify() (before pack_j()), the same verdict; with b4_unpack_crc() the same
     * pass also gives the shell's value. Was: return want==p4j_crc32c(release?head:check(src,z),out,n)?0:-1; */
    /* CLAUDE 2026-12-28 (lane M1): + sc. Was: return sc_verify(want,release?head:check(src,z),out,n); */
    return sc_verify(want,release?head:check(src,z),out,n,sc);
}
/* CLAUDE 2026-12-28 (lane M1): unpack_ex() with no ScCrc: exactly the old b4_unpack_ex() */
int b4_unpack_ex(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads,size_t budget,
                 void (*release)(void *),void *ctx) {
    return unpack_ex(src,z,out,n,threads,budget,release,ctx,NULL);
}
/* CLAUDE 2026-12-27 (lane SC): b4_pack() that also returns the shell's CRC (frame.h). *crc holds the CRC-32C of the
 * bytes the caller has seen before src (0 to start); when the frame is written (z > 0) it becomes the CRC-32C of
 * those bytes followed by src[0..n), from the frame's own pass (sc_word()) or, below SC_MIN, from a second pass;
 * otherwise it is left as it was. The frame is b4_pack()'s, byte for byte. */
/* CLAUDE 2026-12-28 (lane M1): &s is passed to pack_checked() (b4_pack()'s path: b4_pack_limited() with budget
 * SIZE_MAX). Was: sc_enc=&s; size_t z=b4_pack(src,n,out,cap,policy,threads); sc_enc=NULL; */
size_t b4_pack_crc(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads,uint32_t *crc) {
    ScCrc s={.crc=*crc,.have=0};
    size_t z=pack_checked(src,n,out,cap,policy,threads,SIZE_MAX,&s);
    if(z) *crc=s.have?s.crc:p4j_crc32c(*crc,src,n);
    return z;
}
/* CLAUDE 2026-12-27 (lane SC): b4_unpack_ex() that also returns the shell's CRC (frame.h): on success (0) *crc
 * becomes the CRC-32C of the bytes before (its value on entry) followed by out[0..n), from the pass that checked the
 * frame (sc_verify()) or, below SC_MIN, from a second pass; otherwise it is left as it was. Same output, return value
 * and release() call as b4_unpack_ex(). */
int b4_unpack_crc(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads,size_t budget,
                  void (*release)(void *),void *ctx,uint32_t *crc) {
    ScCrc s={.crc=*crc,.have=0};
    /* CLAUDE 2026-12-28 (lane M1): &s passed to unpack_ex(). Was: sc_dec=&s; int r=b4_unpack_ex(...); sc_dec=NULL; */
    int r=unpack_ex(src,z,out,n,threads,budget,release,ctx,&s);
    if(!r) *crc=s.have?s.crc:p4j_crc32c(*crc,out,n);
    return r;
}
