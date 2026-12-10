/* LZW streams of GIF, TIFF and PDF: decoding, and exact re-creation of the code stream (klzw.c).
 *
 * klzw_analyse decodes a code stream and describes how to write it again from the decoded bytes: a greedy encoder
 * (longest match in the dictionary the decoder builds) or a literal-only one, the positions of the clear codes, the
 * codes where the stream departs from that encoder, whether an end-of-information code follows, the bits that pad the
 * last byte and any bytes after the end. With those, klzw_encode rebuilds every valid stream exactly; the parameters
 * are small when the stream came from an ordinary encoder (giflib, libtiff, ImageIO, PDF writers).
 *
 * Variants: KLZW_GIF (codes packed from the least significant bit, the code size grows when the next free code reaches
 * 2^size), KLZW_TIFF (most significant bit first, grows one code earlier: TIFF and PDF EarlyChange 1) and KLZW_MSB
 * (most significant bit first, no early change: PDF EarlyChange 0). Codes are at most 12 bits; the dictionary stops
 * growing at 4096 entries. Output buffers are malloc'd. Not installed. */
#ifndef KOLMO_ALGO_KLZW_H
#define KOLMO_ALGO_KLZW_H
#include <stddef.h>
#include <stdint.h>

enum { KLZW_GIF = 0, KLZW_TIFF = 1, KLZW_MSB = 2 };
#define KLZW_F_EOI 1u       /* an end-of-information code follows the last data code */
#define KLZW_F_LITERAL 2u   /* base encoder: one root code per byte (instead of the longest match) */

typedef struct { uint32_t at; uint16_t code; } klzw_exc;   /* at: index of the data code (all data codes counted) */
typedef struct {
    uint8_t variant, mcs, flags, pad;   /* pad: the bits after the last code in its last byte, as they were */
    uint32_t nclear; uint32_t *clear;   /* data codes before each clear code, counted from the previous clear */
    uint32_t nexc; klzw_exc *exc;       /* data codes that differ from the base encoder's, in order */
    size_t ntail; uint8_t *tail;        /* bytes after the byte that holds the end of the code stream */
    size_t max_out;                     /* klzw_encode: fail (-1) past this many output bytes; 0 = no limit (not stored) */
} klzw_params;

/* Decode the code stream in[0..n) (variant, minimum code size mcs: 2..8 for GIF, 8 otherwise) and find the parameters
 * that rebuild it. Returns 0; -1 when the stream is not one this module handles (no valid first code); -2 out of
 * memory; -3 decoded size over max_out. *work (may be NULL) accumulates the bytes processed. */
int klzw_analyse(const uint8_t *in, size_t n, int variant, int mcs, size_t max_out, uint8_t **raw, size_t *rawn,
                 klzw_params *p, uint64_t *work);
/* Write the stream for raw[0..n) under p. Returns 0, -1 when p does not fit raw (corrupt), -2 out of memory. */
int klzw_encode(const uint8_t *raw, size_t n, const klzw_params *p, uint8_t **out, size_t *outn);

/* Parameter records: variant | mcs << 4, flags, pad, uvarint(nclear) and the counts, uvarint(nexc) and per exception
 * uvarint(at - previous at) uvarint(code), uvarint(ntail) and the tail bytes. */
size_t klzw_params_size(const klzw_params *p);
size_t klzw_params_put(uint8_t *w, const klzw_params *p);
int klzw_params_get(const uint8_t *r, size_t n, size_t *pos, klzw_params *p);
void klzw_params_free(klzw_params *p);

#endif
