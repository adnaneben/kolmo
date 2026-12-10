/* bzip2 streams: decoding, and exact re-creation of streams written by libbzip2 (kbz2.c).
 *
 * kbz2_analyse decodes one bzip2 stream and finds the parameters under which kbz2_encode, an encoder that makes the
 * same choices as libbzip2 1.0.x (block filling and run-length stage, block sort, MTF, the iterated Huffman tables
 * with their 50-symbol groups), writes the stream again byte for byte. The parameters are the block size of the header,
 * two flags and, for blocks whose rotations repeat, the original-pointer values the block sort chose among equal
 * rotations. Streams from other encoders (lbzip2, randomised blocks of 0.9.0) are refused.
 *
 * Output buffers are malloc'd: free them with free(). Not installed. */
#ifndef KOLMO_ALGO_KBZ2_H
#define KOLMO_ALGO_KBZ2_H
#include <stddef.h>
#include <stdint.h>

#define KBZ2_F_MAXLEN20 1u  /* Huffman code lengths limited to 20 bits (libbzip2 before 1.0.3) instead of 17 */
#define KBZ2_F_FINISH 2u    /* the input came with BZ_FINISH (BZ2_bzBuffToBuffCompress, pbzip2): a block that fills on
                             * the last input byte also takes the pending run, instead of a last block of its own */
typedef struct { uint32_t block, ptr; } kbz2_exc;
typedef struct {
    int level;          /* 1..9: the block size in units of 100 000 bytes, as in the header */
    unsigned flags;     /* KBZ2_F_* */
    uint32_t nexc;      /* blocks whose original pointer is not the one kbz2_encode computes */
    kbz2_exc *exc;      /* in block order; malloc'd (kbz2_params_free) */
    size_t max_out;     /* kbz2_encode: fail (-1) past this many output bytes; 0 = no limit (not stored) */
} kbz2_params;

/* Decode the bzip2 stream at in[0..n) (it may be followed by other bytes). *used: the stream's length in bytes; ptrs:
 * the original pointer of each block (malloc'd, *nblocks entries). Returns 0; -1 when the bytes are not a complete
 * stream with correct CRCs or use a feature this decoder refuses (randomised blocks); -2 out of memory; -3 when the
 * decoded data would exceed max_out bytes. */
int kbz2_decode(const uint8_t *in, size_t n, size_t max_out, uint8_t **out, size_t *outn, size_t *used, uint32_t **ptrs,
                uint32_t *nblocks);

/* A bounded look at a stream before kbz2_analyse: decodes the symbols of the first block only (no inverse BWT, no
 * CRC check) and gives that block's length after the run-length stage and the bytes it took, header included, from
 * which a caller estimates the stream's ratio. Returns 0, or -1 when the first block does not decode, -2 out of memory. */
int kbz2_probe(const uint8_t *in, size_t n, uint32_t *nblock, size_t *bytes);
/* Decode the stream at comp[0..n) and find parameters that rebuild it exactly. Returns 0 (raw, *rawn, *used and *p
 * set), -1 when no parameters rebuild it, -2 out of memory, -3 over max_out. *work (may be NULL) accumulates the bytes
 * processed, for callers that bound their effort. */
int kbz2_analyse(const uint8_t *comp, size_t n, size_t max_out, uint8_t **raw, size_t *rawn, size_t *used, kbz2_params *p,
                 uint64_t *work);

/* Encode raw[0..n) as libbzip2 does under p. Returns 0, -1 for invalid parameters, -2 out of memory. */
int kbz2_encode(const uint8_t *raw, size_t n, const kbz2_params *p, uint8_t **out, size_t *outn);

/* Parameter records: level | flags << 4, uvarint(nexc), then per exception uvarint(block - previous block) and
 * uvarint(ptr). kbz2_params_put writes at most kbz2_params_size bytes; kbz2_params_get returns 0 or -1 (malformed). */
size_t kbz2_params_size(const kbz2_params *p);
size_t kbz2_params_put(uint8_t *w, const kbz2_params *p);
int kbz2_params_get(const uint8_t *r, size_t n, size_t *pos, kbz2_params *p);
void kbz2_params_free(kbz2_params *p);

#endif
