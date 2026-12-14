/* Stream rebuilds (R17): bzip2, GIF and TIFF LZW, TIFF PackBits and PSD RLE inside a file, decoded for Kolmo's coders
 * and rebuilt byte for byte (srb.c, with kbz2.c, klzw.c, kpackbits.c).
 *
 * srb_forward finds the streams (bzip2 streams anywhere: .bz2, .tar.bz2, bzip2 members of tar and zip; GIF images
 * anywhere; LZW and PackBits strips and tiles of a TIFF file and the RLE image data of a PSD or PSB file at offset 0),
 * decodes each, and keeps it only when its parameters rebuild it exactly. The output, the SRB1 layout, is
 *
 *     "SRB1" uvarint(recipe length) recipe body
 *     recipe = uvarint(count), then per stream: uvarint(gap) uvarint(decoded length) kind parameters
 *     kind 1  bzip2 stream               kbz2 parameters (kbz2.h)
 *     kind 2  GIF image data sub-blocks   sub-block form (0: 255-byte blocks, the last shorter; 1: uvarint count and the
 *                                         sizes), then klzw parameters (klzw.h)
 *     kind 3  LZW stream (TIFF strip)     klzw parameters
 *     kind 4  PackBits stream             kpb parameters (kpackbits.h)
 *     kind 5  PSD/PSB RLE image data      uvarint(rows) uvarint(row length) count width (2 or 4), kpb parameters; the
 *                                         stream is the table of row byte counts (big-endian) followed by the rows
 *     body   = for each stream: the gap bytes verbatim, then the decoded content; then the bytes after the last stream
 *
 * uvarints are little-endian base 128 in their shortest form. srb_inverse rebuilds each stream from its decoded content
 * and parameters and returns the original file exactly. Output buffers are malloc'd. Not installed. */
#ifndef KOLMO_ALGO_SRB_H
#define KOLMO_ALGO_SRB_H
#include <stddef.h>
#include <stdint.h>

enum { SRB_K_BZ2 = 1, SRB_K_GIF = 2, SRB_K_LZW = 3, SRB_K_PB = 4, SRB_K_PSD = 5 };
#define SRB_KINDS_ALL 0x3Eu           /* bit k: kind k is looked for */
#define SRB_LAYOUT_FACTOR 64u         /* the layout is at most 64 x input + 1 MiB (or max_layout) */
#define SRB_LAYOUT_SLACK (1u << 20)
#define SRB_MIN_STREAM 32u            /* smallest stream considered, in bytes */
/* srb_inverse's working memory besides the layout and its output buffer (at most cap bytes): one stream's re-encoding
 * (at most what is left of cap) and the coders' tables, the largest being bzip2's at block size 9 (the block, its
 * pointers and MTF values, about 6 MiB, and the suffix sort of the doubled block, about 18 MiB). A codec-58 frame
 * declares (byte 11) the nested frame's figure + srb_dec_need (2 x original + layout + parameters + SRB_DEC_WORK), and the decoder checks the
 * same sum against it before allocating (core/decode.c). */
#define SRB_DEC_WORK (32u << 20)
/* One stream's parameters, read from the recipe while it is rebuilt, take at most this many bytes per recipe byte
 * (bzip2 and LZW exceptions: 8 bytes per 2 or more; LZW clear counts: 4 per 1 or more; tails and PackBits headers: 1
 * per 1). The declared figure counts SRB_PARAM_FACTOR x the recipe's length beside SRB_DEC_WORK (srb_dec_need). */
#define SRB_PARAM_FACTOR 4u
/* the recipe length of an SRB1 layout (0, or -1 when the bytes are not one) */
int srb_recipe_len(const uint8_t *in, size_t n, uint64_t *rl);
/* the memory srb_inverse needs for a layout of tn bytes whose recipe is rl bytes, into an output of orig bytes:
 * the layout, the output and one stream's re-encoding (2 x orig), the parameters and the coders' tables */
static inline uint64_t srb_dec_need(uint64_t orig, uint64_t tn, uint64_t rl) {
    return 2 * orig + tn + (uint64_t)SRB_PARAM_FACTOR * rl + SRB_DEC_WORK;
}

typedef struct {
    unsigned kinds;          /* SRB_KINDS_ALL when 0 */
    uint64_t max_layout;     /* 0: the default above; otherwise the layout is also at most this many bytes */
    unsigned bz2_max_permille;   /* 0: every bzip2 stream; else a stream whose first block takes more than this many
                                  * thousandths of its decoded length is left as it is (kbz2_probe, before analysis) */
    unsigned bz2_max_permille_embedded;   /* the same for a stream that does not start the file (a tar or zip member,
                                           * the second stream of several); 0: bz2_max_permille */
    uint64_t min_comp;       /* when the streams kept hold fewer compressed bytes than this, no layout is built */
} srb_opts;
typedef struct {
    uint32_t found[6], rebuilt[6];    /* by kind */
    uint64_t comp_bytes, raw_bytes;   /* compressed and decoded bytes of the rebuilt streams */
} srb_stats;

/* 0 on success (the output is the input with an empty recipe when nothing is rebuilt), -1 when out of memory, 1 when
 * the streams kept hold fewer than opts->min_comp compressed bytes (no output; stats are filled). The output is a
 * function of the input and the options. opts and stats may be NULL. */
int srb_forward(const uint8_t *in, size_t n, const srb_opts *opts, uint8_t **out, size_t *outn, srb_stats *stats);
/* 0 on success; -1 when the input is not a valid SRB1 layout, or the result would exceed cap bytes; -2 out of memory. */
int srb_inverse(const uint8_t *in, size_t n, size_t cap, uint8_t **out, size_t *outn);
/* the number of bytes srb_forward would add to the input at most when it rebuilds nothing: 4 + 1 + 1 */
#define SRB_EMPTY_OVERHEAD 6u

#endif
