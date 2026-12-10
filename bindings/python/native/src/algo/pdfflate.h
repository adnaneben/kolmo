/* PDF FlateDecode streams: exact re-creation of zlib-compressed streams (pdfflate.c).
 *
 * kolmo_pdfd_forward finds zlib streams in a file (after every "stream" keyword), inflates each one, and keeps it when
 * one zlib setting rebuilds the stream byte for byte (or, failing that, when the reconstruction of kreflate.h does): level 1-9 with its header's window size, memLevel 1-9, and
 * strategy default, Z_FILTERED, Z_HUFFMAN_ONLY, Z_RLE or Z_FIXED; or stored blocks of one size (zlib level 0). A
 * rebuilt stream is replaced by its inflated content; everything else stays verbatim. The output, the PDX1 layout, is
 *
 *     "PDX1" uvarint(recipe length) recipe body
 *     recipe = uvarint(count), then per stream: uvarint(gap) uvarint(inflated length) kind parameters
 *     kind 0 (a zlib setting): level | strategy << 4, memLevel, windowBits                          (3 bytes)
 *     kind 1 (stored blocks):  windowBits | FLEVEL << 4 | extra << 6, uvarint(block size 1..65535)
 *     kind 2 (a reconstruction): uvarint(diff length), the diff of algo/kreflate.h (any encoder's deflate stream)
 *     kind 3 (a JPEG): uvarint(stream length); the content is the image codec's stream (codec 52) for the stream
 *     kind byte bit 5 (PDFD_F_FONT): the content is the font transform's layout (transforms/font.c, "KFT1") of
 *                  an sfnt or CFF font program; after the kind's parameters comes uvarint(the program's length)
 *     kind 4 (LZW): uvarint(parameter length), the parameter record of algo/klzw.h; the content is the decoded bytes
 *     kinds 5-15: reserved; this decoder refuses them
 *     kind byte bit 4 (PDFD_F_TYPE1): the content is a Type 1 font program held decrypted; after the kind's
 *                  parameters come uvarint(L1) uvarint(L2), the eexec section's place in the content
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

#define PDFD_T1_MAX (4u << 20)        /* largest Type 1 font program that is held decrypted */
/* what the inverse allocates beside its output (kolmo_pdfd_scratch): zlib's state; for reconstructed streams the
 * reference encoder's state and, per byte of the largest such content, the stream twice (each at most twice the
 * content) and the tokens of a block; a copy of the largest font program */
#define PDFD_SCRATCH_BASE ((uint64_t)2 << 20)
#define PDFD_SCRATCH_REFLATE ((uint64_t)2 << 20)
#define PDFD_SCRATCH_REFLATE_X 12u
#define PDFD_FONT_MAX PDFD_MAX_INFLATE   /* largest font program given to the font transform */
#define PDFD_SCRATCH_FONT ((uint64_t)1 << 20)   /* a font record: this and four times the program (the program, the transform's tables) */
#define PDFD_SCRATCH_FONT_X 4u
#define PDFD_SCRATCH_LZW ((uint64_t)1 << 20)   /* an LZW record: this, PDFD_SCRATCH_LZW_X times its content (the code stream is
                                                * at most 1.5 times the content, in a buffer that doubles: 3 times, and
                                                * 4.5 while it grows) and four times its parameters */
#define PDFD_SCRATCH_LZW_X 5u

enum { PDFD_KIND_ZLIB = 0, PDFD_KIND_STORED = 1, PDFD_KIND_REFLATE = 2, PDFD_KIND_JPEG = 3, PDFD_KIND_LZW = 4 };
/* what a recipe holds (kolmo_pdfd_scratch): the PDF frame's plan names it, so that a reader can count the decoding
 * work without decoding the layout */
#define PDFD_HAS_REFLATE 1
#define PDFD_HAS_JPEG 2
/* The codecs of the library's translation unit that the layout calls. JPEG (codecs/kjpg.c) for DCTDecode streams:
 * jpeg_enc returns the bytes written or 0 (not coded); jpeg_dec returns 0 when out holds exactly n bytes; jpeg_need
 * is jpeg_dec's working memory, 0 when the stream is not valid. Fonts (transforms/font.c) for the sfnt and CFF
 * programs of FontFile2 and FontFile3 streams: font_sniff is a cheap check, font_fwd returns the malloc'd layout
 * (or NULL), font_inv returns 0 when out holds the n original bytes. NULL, or NULL members (the standalone tests):
 * those streams stay as they are, and records that need a missing codec do not decode. */
typedef struct {
    size_t (*jpeg_enc)(const uint8_t *in, size_t n, uint8_t *out, size_t cap);
    int (*jpeg_dec)(const uint8_t *in, size_t cn, uint8_t *out, size_t n);
    uint64_t (*jpeg_need)(const uint8_t *in, size_t cn, uint64_t n);
    int (*font_sniff)(const uint8_t *s, size_t n);
    uint8_t *(*font_fwd)(const uint8_t *s, size_t n, size_t *tn);
    int (*font_inv)(const uint8_t *t, size_t tn, uint8_t *out, size_t n);
    int (*jpeg_gate)(const uint8_t *in, size_t n);   /* NULL: every JPEG stream; else only those it returns 1 for (the JPEG lane's own gate) */
} kolmo_pdfd_codecs;
#define PDFD_F_TYPE1 0x10             /* flag in the kind byte: the content is a Type 1 font program, decrypted */
#define PDFD_F_FONT 0x20              /* flag in the kind byte: the content is the font transform's layout of the stream's content */
/* kolmo_pdfd_opts.kinds: bit s = zlib strategy s (0 default, 1 filtered, 2 Huffman only, 3 RLE, 4 fixed), bit 5 =
 * stored, bit 6 = reconstruction (algo/kreflate.h), bit 7 = Type 1 font programs decrypted, bit 8 = JPEG streams */
#define PDFD_K_DEFAULT 1u
#define PDFD_K_STORED 32u
#define PDFD_K_ZLIB 63u               /* every exact zlib setting */
#define PDFD_K_REFLATE 64u
#define PDFD_K_TYPE1 128u
#define PDFD_K_JPEG 256u              /* DCTDecode streams through opts.jpeg */
#define PDFD_K_LZW 512u               /* LZWDecode streams (algo/klzw.h) */
#define PDFD_K_FONT 1024u             /* sfnt and CFF font programs through opts.codecs */
#define PDFD_K_ALL 2047u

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
    const kolmo_pdfd_codecs *codecs;   /* NULL: DCTDecode streams and font programs stay as they are */
} kolmo_pdfd_opts;

typedef struct {
    uint32_t streams;         /* zlib streams found and inflated */
    uint32_t matched;         /* of those past the gate: streams with a setting */
    uint32_t matched_kind[6]; /* by strategy 0-4, and stored (5) */
    uint32_t matched_mem[10]; /* zlib settings by memLevel */
    uint32_t rebuilt;         /* streams replaced by their content (matched, and kept by the trial) */
    uint64_t deflate_bytes;   /* compressed bytes of the rebuilt streams */
    uint64_t inflated_bytes;  /* inflated bytes of the rebuilt streams */
    uint32_t reflated;        /* of matched: streams described by a reconstruction diff */
    uint32_t type1;           /* of matched: Type 1 font programs held decrypted */
    uint64_t diff_bytes;      /* bytes of the reconstruction diffs */
    uint32_t jpeg_seen, jpeg; /* DCTDecode streams offered to the image codec, and those it replaced */
    uint64_t jpeg_in, jpeg_out; /* their bytes before and after */
    uint32_t fonts;           /* of matched: sfnt and CFF programs held as the font transform's layout */
    uint64_t font_in, font_out; /* their bytes before and after the transform */
    uint32_t lzw_seen, lzw;   /* LZWDecode streams found, and those replaced by their decoded bytes */
    uint64_t lzw_in, lzw_out; /* their bytes before and after */
} kolmo_pdfd_stats;

/* 0 on success, -1 when out of memory. Never fails on input that is not a PDF: the output is then the input with an
 * empty recipe. The output is a function of the input and the options. opts and stats may be NULL. */
int kolmo_pdfd_forward(const uint8_t *in, size_t n, const kolmo_pdfd_opts *opts, uint8_t **out, size_t *outn, kolmo_pdfd_stats *stats);

/* 0 on success, -1 when the input is not a valid output of kolmo_pdfd_forward (or is out of memory). kolmo_pdfd_inverse_into
 * writes into the caller's buffer and fails when the result is longer than cap. */
int kolmo_pdfd_inverse(const uint8_t *in, size_t n, uint8_t **out, size_t *outn, const kolmo_pdfd_codecs *codecs);
int kolmo_pdfd_inverse_into(const uint8_t *in, size_t n, uint8_t *out, size_t cap, size_t *outn, const kolmo_pdfd_codecs *codecs);
/* The same bytes, with the records rebuilt on up to `threads` threads (at most PDFD_PAR_THREADS): each stream is a
 * function of its record, so a batch of records is rebuilt side by side into buffers of its own and written in
 * order. Beside what kolmo_pdfd_scratch gives for one worker, every further worker needs that figure again, and the
 * buffers of a batch hold at most about twice par_mem bytes (0: PDFD_PAR_MEM; a batch is always at least one
 * record). threads <= 1 is kolmo_pdfd_inverse_into. The codecs' functions must be safe to call from several
 * threads at once. */
#define PDFD_PAR_THREADS 64
#define PDFD_PAR_MEM ((uint64_t)64 << 20)
int kolmo_pdfd_inverse_into_mt(const uint8_t *in, size_t n, uint8_t *out, size_t cap, size_t *outn, const kolmo_pdfd_codecs *codecs,
                               int threads, uint64_t par_mem);

/* The bytes the inverse allocates for this layout beside its output (a function of the recipe and, for JPEG records,
 * of their streams' headers); 0 when the recipe is not valid. *flags (may be NULL): PDFD_HAS_*. */
uint64_t kolmo_pdfd_scratch(const uint8_t *in, size_t n, const kolmo_pdfd_codecs *codecs, int *flags);
/* A census of the file's streams of min_comp stored bytes and more, by the filter their dictionary names: one pass
 * over the stream keywords, nothing is decoded (a few ms per 100 MB). Stored bytes per kind: Flate, DCT streams that
 * jpeg_gate accepts (all when NULL), other DCT streams, LZW. It only informs a caller's decision to run the forward
 * pass at all; it is a function of the input and min_comp. */
typedef struct { uint64_t flate, dct_gated, dct_other, lzw; uint32_t streams; } kolmo_pdfd_kinds;
void kolmo_pdfd_census(const uint8_t *in, size_t n, size_t min_comp, int (*jpeg_gate)(const uint8_t *in, size_t n), kolmo_pdfd_kinds *c);

#endif
