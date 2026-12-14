/* PackBits (TIFF compression 32773, PSD and PSB RLE rows): decoding and exact rebuild (kpackbits.c).
 *
 * A PackBits stream is a sequence of headers, each followed by its data: h < 128 copies h + 1 literal bytes, h > 128
 * repeats the next byte 257 - h times, h = 128 does nothing. The decoded bytes and the header sequence give the stream
 * back exactly; when one of the reference encoders (runs of at least 2 or at least 3 bytes coded as runs, 128-byte
 * pieces) produces the same headers, the headers are not stored at all.
 *
 * A stream may be cut into segments that are coded on their own (PSD rows): kpb_analyse_seg and kpb_encode_seg work on
 * one segment and share the header list. Output buffers are malloc'd. Not installed. */
#ifndef KOLMO_ALGO_KPACKBITS_H
#define KOLMO_ALGO_KPACKBITS_H
#include <stddef.h>
#include <stdint.h>

enum { KPB_EXPLICIT = 0, KPB_RUN2 = 2, KPB_RUN3 = 3 };
typedef struct {
    uint8_t mode;                /* KPB_EXPLICIT: the headers are stored; KPB_RUN2/3: a reference encoder */
    size_t nhdr, cap; uint8_t *hdr;   /* the headers, in order (KPB_EXPLICIT) */
    unsigned ok;                 /* analysis: bit m set while reference encoder m still matches every segment */
    size_t max_out;              /* kpb_encode_seg: fail (-1) when *outn would pass this; 0 = no limit (not stored) */
} kpb_params;

/* Analyse one segment in[0..n): decode it whole (it must end exactly at the end of its last header's data), append
 * its decoded bytes to *raw (grown with realloc, *rawn updated, at most max_out in all) and its headers to p. Start
 * with p zeroed and p->ok = (1 << KPB_RUN2) | (1 << KPB_RUN3). Returns 0, -1 (not valid PackBits), -2 out of memory,
 * -3 over max_out. */
int kpb_analyse_seg(const uint8_t *in, size_t n, size_t max_out, uint8_t **raw, size_t *rawn, kpb_params *p);
/* After the last segment: choose the reference encoder if one matched (drops the headers). */
void kpb_finish(kpb_params *p);
/* Encode one segment raw[0..n) and append it to *out (realloc'd; *outn and *cap updated); *hpos is the cursor in the
 * header list for KPB_EXPLICIT. Returns 0, -1 (headers do not fit raw), -2 out of memory. */
int kpb_encode_seg(const uint8_t *raw, size_t n, const kpb_params *p, size_t *hpos, uint8_t **out, size_t *outn, size_t *cap);

/* Records: mode, then for KPB_EXPLICIT uvarint(nhdr) and the header bytes. */
size_t kpb_params_size(const kpb_params *p);
size_t kpb_params_put(uint8_t *w, const kpb_params *p);
int kpb_params_get(const uint8_t *r, size_t n, size_t *pos, kpb_params *p);
void kpb_params_free(kpb_params *p);

#endif
