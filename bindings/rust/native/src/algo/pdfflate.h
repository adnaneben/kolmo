/* PDF FlateDecode streams: exact re-creation of zlib-compressed streams (pdfflate.c).
 *
 * kolmo_pdfd_forward finds zlib streams in a file (after every "stream" keyword), inflates each one, and keeps it only when
 * one zlib setting rebuilds the stream byte for byte: level 1-9 with its header's window size, memLevel 1-9, and
 * strategy default, Z_FILTERED, Z_HUFFMAN_ONLY, Z_RLE or Z_FIXED; or stored blocks of one size (zlib level 0). A
 * rebuilt stream is replaced by its inflated content; everything else stays verbatim. The output, the PDX1 layout, is
 *
 *     "PDX1" uvarint(recipe length) recipe body
 *     recipe = uvarint(count), then per stream: uvarint(gap) uvarint(inflated length) kind parameters
 *     kind 0 (a zlib setting): level | strategy << 4, memLevel, windowBits                          (3 bytes)
 *     kind 1 (stored blocks):  windowBits | FLEVEL << 4 | extra << 6, uvarint(block size 1..65535)
 *     kinds 2-255: reserved for other ways to describe a stream (a reconstruction of encoders that are not zlib,
 *                  with its own parameters after the kind byte); this decoder refuses them
 *     body   = for each stream: the gap bytes verbatim, then the inflated content; then the bytes after the last stream
 *
 * uvarints are little-endian base 128 in their shortest form. kolmo_pdfd_inverse re-deflates each inflated segment with the
 * recorded setting and returns the original file exactly. FORMAT.md, section 7.5, is the normative description.
 *
 * Output buffers are malloc'd: free them with free(). Not installed. */
#ifndef KOLMO_ALGO_PDFFLATE_H
#define KOLMO_ALGO_PDFFLATE_H
#include <stddef.h>
#include <stdint.h>

#define PDFD_MIN_COMP 4096u           /* default gate: the smallest compressed stream that is considered */
#define PDFD_MAX_INFLATE (24u << 20)  /* largest inflated stream, for both directions (C19 cap) */
#define PDFD_LAYOUT_FACTOR 8u         /* default layout budget: the output is at most 8 x input + 1 MiB (+ the recipe) */
#define PDFD_LAYOUT_SLACK (1u << 20)

enum { PDFD_KIND_ZLIB = 0, PDFD_KIND_STORED = 1 };
/* kolmo_pdfd_opts.kinds: bit s = zlib strategy s (0 default, 1 filtered, 2 Huffman only, 3 RLE, 4 fixed), bit 5 = stored */
#define PDFD_K_DEFAULT 1u
#define PDFD_K_STORED 32u
#define PDFD_K_ALL 63u

typedef struct {
    uint32_t min_comp;       /* gate in bytes of compressed stream; 0: PDFD_MIN_COMP */
    uint32_t kinds;          /* settings searched (PDFD_K_*); 0: all */
    size_t max_inflate;      /* largest inflated stream considered; 0 or more than PDFD_MAX_INFLATE: PDFD_MAX_INFLATE */
    uint64_t max_layout;     /* budget for the body (input - rebuilt streams + their content); 0: the default above */
    /* keep-smaller: when set, a stream that has a setting is rebuilt only if trial() (the size its inflated content
     * codes to on its own; 0: unknown) plus its record is smaller than the stream. It must be a function of the
     * bytes it is given. */
    size_t (*trial)(void *ctx, const uint8_t *content, size_t n);
    size_t trial_min;        /* the trial is asked only for contents of at least this many bytes; smaller ones are rebuilt */
    void *ctx;
} kolmo_pdfd_opts;

typedef struct {
    uint32_t streams;         /* zlib streams found and inflated */
    uint32_t matched;         /* of those past the gate: streams with a setting */
    uint32_t matched_kind[6]; /* by strategy 0-4, and stored (5) */
    uint32_t matched_mem[10]; /* zlib settings by memLevel */
    uint32_t rebuilt;         /* streams replaced by their content (matched, and kept by the trial) */
    uint64_t deflate_bytes;   /* compressed bytes of the rebuilt streams */
    uint64_t inflated_bytes;  /* inflated bytes of the rebuilt streams */
} kolmo_pdfd_stats;

/* 0 on success, -1 when out of memory. Never fails on input that is not a PDF: the output is then the input with an
 * empty recipe. The output is a function of the input and the options. opts and stats may be NULL. */
int kolmo_pdfd_forward(const uint8_t *in, size_t n, const kolmo_pdfd_opts *opts, uint8_t **out, size_t *outn, kolmo_pdfd_stats *stats);

/* 0 on success, -1 when the input is not a valid output of kolmo_pdfd_forward (or is out of memory). kolmo_pdfd_inverse_into
 * writes into the caller's buffer and fails when the result is longer than cap. */
int kolmo_pdfd_inverse(const uint8_t *in, size_t n, uint8_t **out, size_t *outn);
int kolmo_pdfd_inverse_into(const uint8_t *in, size_t n, uint8_t *out, size_t cap, size_t *outn);

#endif
