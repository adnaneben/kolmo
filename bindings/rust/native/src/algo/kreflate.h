/* Kolmo reflate (kreflate): exact reconstruction of any valid DEFLATE stream from its inflated content plus a small
 * "diff". Copyright 2026 Adnane Aqartit and contributors, Apache-2.0.
 *
 *     analyse(deflate bytes)  ->  raw bytes (the inflated content) + diff
 *     rebuild(raw bytes, diff) ->  the same deflate bytes, bit for bit
 *
 * The stream may come from any encoder (zlib, libdeflate, zopfli, 7-Zip, miniz, Adobe, Quartz, ...). The diff holds
 * what the content alone does not determine: the block boundaries and types, the choice between a literal and a match
 * and which match, and the Huffman code lengths and their run-length coding. Each of these is predicted by a reference
 * encoder (a parameterised model of zlib's deflate, whose parameters the analysis estimates and records) and only the
 * difference from the prediction is coded, with an adaptive binary range coder. For a stream that zlib wrote, the diff
 * is a few bytes per block; for other encoders it grows with how far their choices are from the reference encoder's.
 *
 * Worst case: the analysis refuses (KRF_E_COST) when the diff is larger than a set fraction of the stream; the caller
 * then keeps that stream verbatim. The analysis also proves its own result: it returns KRF_OK only after rebuild() has
 * reproduced the input bits from the raw bytes and the diff.
 *
 * Deterministic, single-threaded, no global state: one call works on one stream, and calls on different streams can
 * run on different threads. The result does not depend on the host (integer arithmetic only). Not wired into frames
 * or the CLI. Design notes and provenance: src/algo/kreflate.c. */
#ifndef KOLMO_ALGO_KREFLATE_H
#define KOLMO_ALGO_KREFLATE_H
#include <stddef.h>
#include <stdint.h>

#define KRF_OK         0
#define KRF_E_INVALID (-1)  /* analyse: not a valid deflate stream (or one this module does not model);
                               rebuild: the diff is corrupt or does not belong to these raw bytes */
#define KRF_E_NOMEM   (-2)
#define KRF_E_COST    (-3)  /* analyse: the diff exceeds the bound; keep the stream verbatim */
#define KRF_E_LIMIT   (-4)  /* the inflated size, the output size or the work budget exceeds its limit */

#define KRF_DEFAULT_MAX_RAW   ((size_t)1 << 30)
#define KRF_DEFAULT_PERMILLE  100u            /* diff at most 10% of the compressed stream */
#define KRF_DIFF_FLOOR        24u             /* ... or this many bytes, whichever is larger */

typedef struct {
    size_t   max_raw;           /* largest inflated size accepted (0: KRF_DEFAULT_MAX_RAW) */
    uint32_t max_diff_permille; /* bound on diff size, in 1/1000 of the stream's compressed bytes
                                   (0: KRF_DEFAULT_PERMILLE; >= 1000000: no bound) */
    int      window_bits;       /* 8..15 when the caller knows the encoder's window (zlib header), else 0 */
} krf_opts;

/* What the analysis found, for reports. */
typedef struct {
    uint32_t blocks, stored_blocks, fixed_blocks, dynamic_blocks;
    uint64_t tokens, matches;
    uint64_t predicted;     /* tokens the reference encoder predicted exactly */
    uint32_t preset;        /* index of the chosen reference parameters (kreflate.c, rf_presets), +100 when
                               the hash has 16 bits (memLevel 9), +200 with the deep candidate search */
} krf_info;

/* Raw deflate (RFC 1951). in[0..n) must start with a deflate stream; *used receives its length in bytes (the stream
 * ends in the middle of its last byte or at its end; the bytes after it are not looked at). On KRF_OK, *raw and *diff
 * are malloc'd buffers (free() them); on any other result they are NULL. opts and info may be NULL. */
int kolmo_reflate_analyse(const uint8_t *in, size_t n, const krf_opts *opts, uint8_t **raw, size_t *rawn,
                          uint8_t **diff, size_t *diffn, size_t *used, krf_info *info);

/* The inverse. max_out bounds the output (pass the known stream length, or a limit): a diff that claims more is
 * refused with KRF_E_LIMIT before anything is allocated. On KRF_OK, *out is a malloc'd buffer of *outn bytes.
 * Safe on hostile input: every read and write is bounds-checked, and the work is bounded by the lengths given. */
int kolmo_reflate_rebuild(const uint8_t *raw, size_t rawn, const uint8_t *diff, size_t diffn, size_t max_out,
                          uint8_t **out, size_t *outn);

/* zlib streams (RFC 1950: two header bytes, deflate, Adler-32), the form of a PDF FlateDecode stream and of PNG
 * IDAT data. The diff also carries the header bytes, and the checksum when it is not the content's Adler-32.
 * Streams with a preset dictionary are refused (KRF_E_INVALID). *used = 2 + deflate length + 4. */
int kolmo_reflate_zlib_analyse(const uint8_t *in, size_t n, const krf_opts *opts, uint8_t **raw, size_t *rawn,
                               uint8_t **diff, size_t *diffn, size_t *used, krf_info *info);
int kolmo_reflate_zlib_rebuild(const uint8_t *raw, size_t rawn, const uint8_t *diff, size_t diffn, size_t max_out,
                               uint8_t **out, size_t *outn);
#endif
