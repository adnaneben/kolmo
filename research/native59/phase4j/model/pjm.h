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
 *  - One heap allocation per call of a fixed size (pjm_state_bytes(), 2,504,772 bytes) that holds the whole model
 *    and its O(1) tables; nothing grows with n. Every call initialises all of it: 0.3 to 0.5 million instructions
 *    before the first byte, which dominates on blocks of a few hundred bytes (DESIGN.md, "Not done").
 *  - n may be 0 .. 2^31-1. The largest block tested is 45,621,044 bytes.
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

/* A capacity that always suffices for pjm_enc on n bytes. */
size_t pjm_bound(size_t n);

/* Size in bytes of the one allocation each call makes. */
size_t pjm_state_bytes(void);

#endif
