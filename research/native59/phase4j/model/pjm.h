/* SPDX-License-Identifier: Apache-2.0
 *
 * pjm.h: second-stage model for one block-sorted block ("PJM", phase 4J model probe).
 *
 * WHAT: codes the block-sorted byte string of one block (the last column of a Burrows-Wheeler transform, n bytes,
 *       as research/native59/phase4b/sort.c b4_forward writes it) into a compact byte stream and back.
 *       Standalone probe: it does not code the primary row and has no frame, checksum or block splitting; the
 *       integration lane wraps it.
 * WHO:  Claude, 2026-12-17, lane D of the native codec performance programme. New code. It contains no code from
 *       Codex and none from any compression library; the design and its sources are in DESIGN.md beside this file.
 *
 * Properties the frame can rely on:
 *  - Integer arithmetic only. The bytes depend on the input and the preset, never on the CPU or on threads.
 *  - Single forward pass over the model (the encoder adds one counting pass to shape the symbol tree).
 *  - One state of a fixed size (pjm_state_bytes(); lane D's figure was 2,504,772 bytes, see lane J's note below) that holds the whole model and its O(1)
 *    tables; nothing grows with n. Lane D's note said "one heap allocation per call; every call initialises all of
 *    it". CLAUDE 2026-12-17 (lane F): corrected to what the code does since lane E (lanes/E-verify.md, finding 3):
 *     - allocation: pjm_dec() and pjm_enc_ws(..., ws = NULL, ...) (so pjm_enc() and pjm_enc_preset()) allocate the
 *       state per call; pjm_enc_ws() with a work area ws uses it and allocates nothing (the P4J2 frame passes the
 *       tail of its sort-order buffer, which holds bytes of the sort: the state is NOT zeroed);
 *     - initialisation: model_init() writes every field the stream's preset reads, and only those: the tables of
 *       all presets (t1, la, lb, lm, hd, the node weights and t0, wl), plus t2 and tr for strong, plus the final
 *       maps apt and apl for fast and strong. The rest of the area keeps whatever it held and is never read (the
 *       verifier ran the encoder on work areas pre-filled with 00, FF, A5 and random bytes: same streams). So
 *       lite and mix touch about 0.65 MB, fast 1.4 MB, strong 1.7 to 2.4 MB. The cost is still 0.3 to 0.5 million
 *       instructions before the first byte, which dominates on blocks of a few hundred bytes (DESIGN.md);
 *     - strong's hashed table t2 is sized by the block length: 2^t2_bits(n) of its 2^18 slots are initialised and
 *       used, 2^16 for n <= 512 KiB, 2^17 for n <= 1 MiB, 2^18 above (lane E). Lane D's stand-alone probe used 2^18
 *       for every n, so for strong on blocks of at most 1 MiB lane D's streams and lane E's (the P4J2 frame's)
 *       differ, and neither decoder decodes the other's correctly (by construction; not run); lite, mix and fast are
 *       unchanged. The stream's first byte does not mark this; FORMAT.md, "Version 2", records it for P4J2.
 *  - CLAUDE 2026-12-17 (lane G): the stream is now VERSION 2 (pjm.c, "STREAM"): a block of n bytes is cut into
 *    K = pjm_segments(n) independent segments (1 below 8 MiB, one per 4 MiB up to 8), each with its own model
 *    state, symbol tree and coder; version 1 streams (first byte 0x40..0x47) are refused. A block of one segment
 *    still has a 1-byte header, so blocks under 8 MiB code to the same length as before (bytes differ only in
 *    the first byte). The state is split: pjm_state_bytes() is now the constant tables (about 27 KB) plus ONE
 *    segment's model. Memory and initialisation:
 *     - the encoder at one thread uses ws (or allocates one state) for all its segments in turn; with threads > 1
 *       (pjm_enc_t) every running task allocates one model of its own (at most min(threads, K) at a time);
 *     - the decoder allocates the tables once and one model per running task (one at one thread);
 *     - initialisation is by use: t1, la and apl rows when their symbol first heads a run, the per-node tables
 *       for the nodes of the tree only, `ins` only for fast and strong. Lite and mix touch about 60 KB plus
 *       2.7 KB per distinct run head; fast and strong add 2.4 KB per tree node (apt) and 64 KB (ins); strong adds
 *       t2 (256 KB to 1 MiB by segment length).
 *  - n may be 0 .. 2^31-1. CLAUDE 2026-12-18 (lane J): corrected (R2-verify's note): lane D's "largest block tested
 *    is 45,621,044 bytes" is out of date. Blocks of 64 MiB (round 2) and 128 MiB (R2-verify) have been round-tripped
 *    through the frame; lane J round-tripped all 33 block-sorted panel strings (up to 33,554,432 bytes) and one
 *    67,108,864-byte string (two of them joined) with every preset at 1 and 4 threads (lanes/J.md).
 *  - CLAUDE 2026-12-18 (lane J): the encoder is faster with the same bytes (pjm.c, "THE ENCODER'S DECISION QUEUE",
 *    and DESIGN.md, "Encoder speed (lane J)"). For the frame: pjm_state_bytes() grows by 6,144 bytes (the
 *    encoder's per-symbol path table, 256 x MAX_DEPTH bytes), from 2,505,292 to 2,511,436 bytes on arm64; the
 *    encoder also uses 4 KB more stack per segment task (its decision queue). No interface or stream change.
 *  - CLAUDE 2026-12-18 (lane Q): the decoder is faster with the same bytes (pjm.c, "THE LEAN DECODER WALK") and
 *    the constant tables are now static read-only data computed at build time (pjm.c, "CONSTANT TABLES";
 *    pjm_tables.h, generated by gentables.c), so neither direction computes them per call. For the frame:
 *    pjm_state_bytes() is now one Model only and grows from 2,511,436 to 2,621,008 bytes on arm64 (+109,572):
 *    +131,072 for the decoder's stretch cache s1c (256 x 256 int16) and +2,048 for its code-bit table spread,
 *    -23,552 for the tables that left the state. The encoder never touches s1c or spread (their pages stay
 *    untouched in a fresh allocation); the decoder touches a 512-byte row of s1c per symbol that heads a run.
 *    No interface or stream change.
 *  - The decoder validates everything it reads: a malformed stream returns nonzero and never reads outside
 *    in[0..z) or writes outside bwt[0..n). It is not a checksum: a damaged stream that still parses decodes to
 *    wrong bytes, so the frame keeps its own integrity check.
 */
#ifndef KOLMO_P4J_PJM_H
#define KOLMO_P4J_PJM_H
#include <stddef.h>

enum {
    PJM_LITE = 0,   /* two predictions per decision with fixed weights; nothing else is learned. Cheapest. */
    PJM_MIX = 1,    /* the same two predictions with learned weights */
    PJM_FAST = 2,   /* learned weights and a final probability map chosen by recency state */
    PJM_STRONG = 3, /* four predictions: adds the pair of previous symbols and the recency states */
    PJM_AUTO = 4    /* encoder only: strong, except mix for blocks with more than 0.7 runs per byte (noise-like
                       data, where strong costs far more work for little size). The 0.7 was chosen on the 29
                       development blocks themselves, so treat it as fitted to that panel. */
};

/* Encode with PJM_MIX (the preset nearest the lane's budget of 250 instructions per byte). Returns the number of
 * bytes written to out, or 0 when the stream does not fit in cap bytes (or n is out of range, or the model state
 * cannot be allocated). An empty block codes to one byte. */
size_t pjm_enc(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap);

/* The same with an explicit preset. The stream records the preset actually used (lite, mix, fast or strong). */
size_t pjm_enc_preset(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset);

/* CLAUDE 2026-12-17 (lane E): pjm_enc_preset() with an error flag for the frame. Returns what pjm_enc_preset()
 * returns and sets *err to 1 when the result is 0 because of invalid arguments or a failed allocation, to 0
 * otherwise (0 then means "does not fit in cap"). */
size_t pjm_enc_ex(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, int *err);
/* CLAUDE 2026-12-17 (lane E): pjm_enc_ex() with an optional work area ws of pjm_state_bytes() bytes, 4-byte
 * aligned, owned by the caller and used for the model state instead of an allocation (NULL: allocate). */
size_t pjm_enc_ws(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws, int *err);

/* Decode exactly n bytes from in[0..z). Returns 0 on success, nonzero when the stream is malformed, is not exactly
 * z bytes long, does not describe n bytes, or the model state cannot be allocated. On failure bwt[0..n) holds
 * unspecified bytes. */
int pjm_dec(const unsigned char *in, size_t z, unsigned char *bwt, size_t n);

/* CLAUDE 2026-12-17 (lane G): the same with a thread count. The stream (version 2, pjm.c "STREAM") is cut into
 * pjm_segments(n) independent segments; with threads > 1 they are encoded in parallel. The bytes written do not
 * depend on threads. ws: as for pjm_enc_ws() (used by the one-thread path; the parallel path allocates one model
 * state, pjm_state_bytes() at most, per running thread and frees it before returning). */
size_t pjm_enc_t(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws, int *err,
                 int threads);
/* CLAUDE 2026-12-24 (lane M1) M1-3: pjm_enc_t() with the byte size of the work area ws (at least pjm_state_bytes()
 * when ws is not NULL; pjm_enc_t() passes exactly that). When the area also holds one more model state per extra
 * worker and cap bytes, the parallel path keeps its models and segment slices there instead of allocating models and
 * spreading slices over out; the bytes written are the same in every case (model/pjm.c). */
size_t pjm_enc_tx(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws,
                  size_t wsbytes, int *err, int threads);
/* CLAUDE 2026-12-26 (lane BF): pjm_enc_tx() with each segment's run-head counts given (cnt[k][c]: how many runs of byte
 * c segment k of the column has, its first byte heading one), so that the encoder does not count them again; phase4j's
 * sort counts them while it writes the column. The bytes are pjm_enc_tx()'s. cnt NULL, threads > 1 or PJM_AUTO: the
 * call is pjm_enc_tx()'s. The counts must be exact (a byte that occurs but has no head would get no leaf in a shaped
 * tree): BF_CHECK builds verify them against the column on every segment. */
#include <stdint.h>
size_t pjm_enc_tx_counted(const unsigned char *bwt, size_t n, unsigned char *out, size_t cap, int preset, void *ws,
                          size_t wsbytes, int *err, int threads, const uint32_t (*cnt)[256]);
/* CLAUDE 2026-12-17 (lane G): pjm_dec() with a thread count: the segments are decoded by up to `threads` threads.
 * The result does not depend on threads. pjm_dec(...) is pjm_dec_t(..., 1). */
int pjm_dec_t(const unsigned char *in, size_t z, unsigned char *bwt, size_t n, int threads);
/* CLAUDE 2026-12-17 (lane G): number of segments of a block of n bytes, 1..8 (part of the stream format). */
size_t pjm_segments(size_t n);

/* CLAUDE 2026-12-24 (lane D1): THE DECODER THAT WRITES THE INVERSE'S LINKS (plan/ROUND6.md, lane D1).
 * pjm_dec_links() decodes the same stream as pjm_dec_t(..., 1) (same checks, same verdict) but, instead of the column
 * bytes, writes for every column byte x (x = 0..n-1, in order) the LINK ENTRY of its row r = x + (x >= primary), the
 * row layout of the phase4j inverse (inverse.c): the column itself is never written. Two layouts, chosen by the
 * caller through the pointers:
 *  - plain (map != NULL): map[r] = occ << 8 | c (32 bits), c = the byte, occ = how many bytes c the column holds
 *    before x. map has n + 1 entries; map[primary] is left undefined (the inverse sets it). This is links()' entry
 *    without the start of c's range: the inverse adds starts[c] << 8 (inverse.c b4_inverse_links()).
 *  - compact (pk != NULL, for the inverse's compact links): the 24-bit entry loc << 8 | c of row r at byte 3r of pk
 *    (little-endian), loc = how many rows of r's block of 2^16 rows before r hold c (the primary row holds none);
 *    the primary row's entry is 0; and chk[b * 256 + c] = how many rows before row b << 16 hold c, for every block b
 *    of nblk. Bytes from 3(n + 1) on are left as they are (the inverse zeroes the extra row and the tail).
 * On return cnt[c] = the count of byte c in the column. The other fields are the decoder's own. Returns 0, or
 * nonzero exactly when pjm_dec_t() would (the entries are then unspecified, but never written outside rows 0..n of
 * the layout). Segments are decoded one after another on the calling thread, whatever the stream's segment count,
 * because the occurrence counts run across segments. Memory: one Model (pjm_state_bytes()), as pjm_dec_t() at one
 * thread. */
#include <stdint.h>
typedef struct {
    uint32_t *map;       /* plain layout, or NULL */
    uint8_t *pk;         /* compact layout, or NULL */
    uint32_t *chk;       /* compact: nblk x 256 counts */
    uint32_t nblk;       /* compact: blocks of 2^16 rows, ((n + 1) >> 16) + 1 */
    uint32_t primary;    /* the primary row, 1..n */
    uint32_t cnt[256];   /* out: the count of every byte */
    /* the decoder's own state */
    uint32_t loc[256], row, ev, nbdone; /* local counts (compact), next row, the writers' room, blocks done */
} PjmLinks;
int pjm_dec_links(const unsigned char *in, size_t z, size_t n, PjmLinks *links);

/* A capacity that always suffices for pjm_enc on n bytes. */
size_t pjm_bound(size_t n);

/* Size in bytes of the model state (the allocation a call makes when it has no work area; see above). */
size_t pjm_state_bytes(void);

#endif
