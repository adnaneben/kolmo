/* Conformance interface of the block-sorting stages (docs/independence/COMPAT_SPEC.md). Apache-2.0, Kolmo contributors.

   An implementation of one or more stages plugs into the harness through an indep_impl table. A NULL entry means
   "this implementation does not provide the stage": the harness then skips it for that implementation. Every
   signature, size rule and return convention here is the one the codec glue relies on today (COMPAT_SPEC.md part 1),
   so an adapter for a new implementation is a few lines of wrappers.

   Return codes are Kolmo's KB_* codes (src/algo/bytes.h): 0 OK, -1 bad parameter, -2 out of memory, -3 not
   compressible, -4 not supported, -5 unexpected end of block, -6 data corrupt. Sizes are returned as positive ints. */
#ifndef KOLMO_TESTS_INDEP_H
#define KOLMO_TESTS_INDEP_H
#include <stddef.h>
#include <stdint.h>

/* Codec 18 encoder parameters: the same fields as kolmo_bwt_params (src/codecs/bwt_stream.h), repeated here so that
   the interface does not depend on that header. */
typedef struct {
    int lzp_hash, lzp_min;   /* LZP table bits 10..28 and minimum match 16..255; lzp_min 0: no LZP */
    int coder;               /* 1 static QLFC, 2 adaptive QLFC */
    int index_log2;          /* log2 of the aux-index interval; 0: the default rule (COMPAT_SPEC 2.3) */
    int min_block;           /* smallest QLFC coder block in bytes; 0: the default split (COMPAT_SPEC 2.5) */
    int static_pct;          /* adaptive: fall back to static when adaptive gains less than this percent; 0: never */
} indep_bwt_params;

typedef struct {
    const char *name;
    /* SA: suffix array of T[0..n) (n entries, the empty suffix excluded, lexicographic order with a shorter suffix
       before every extension of it). Returns 0, or a negative code. Optional: an implementation that builds the BWT
       without materialising a suffix array may leave it NULL. */
    int (*sa)(const uint8_t *T, int32_t *SA, int32_t n, int threads);
    /* Forward BWT with aux indexes (kolmo_sais_bwt_aux contract): U may equal T, A is n int32 of scratch, r a power of
       two >= 2, I receives (n - 1) / r + 1 entries. 0, -1 bad arguments, -2 out of memory. */
    int32_t (*bwt_aux)(const uint8_t *T, uint8_t *U, int32_t *A, int32_t n, int32_t r, int32_t *I, int32_t threads);
    /* Inverse BWT (kolmo_sais_unbwt_aux contract): A is n + 1 int32 of scratch, r = n or a power of two >= 2. */
    int32_t (*unbwt_aux)(const uint8_t *T, uint8_t *U, int32_t *A, int32_t n, int32_t r, const int32_t *I, int32_t threads);
    /* LZP (kolmo_lzp_compress / kolmo_lzp_decompress contracts). */
    int (*lzp_compress)(const uint8_t *in, uint8_t *out, int n, int hash_bits, int min_len, int threads);
    int (*lzp_decompress)(const uint8_t *in, int in_size, uint8_t *out, int out_cap, int hash_bits, int min_len, int threads);
    /* QLFC with its coder-block framing (kolmo_qlfc_compress_min / kolmo_qlfc_decompress contracts). */
    int (*qlfc_compress)(const uint8_t *in, uint8_t *out, int n, int coder, int min_block, int threads);
    int (*qlfc_decompress)(const uint8_t *in, int in_size, uint8_t *out, int out_cap, int coder, int threads);
    /* Range coder (KRC): bits[i] in {0,1} coded with probs[i] (12-bit probability of a 0, 1..4095), no framing.
       Encode returns the size or -3 when it does not fit cap; decode returns 0 or a negative code. */
    int (*rc_encode)(const uint8_t *bits, const uint16_t *probs, int nbits, uint8_t *out, int cap);
    int (*rc_decode)(const uint8_t *in, int in_size, const uint16_t *probs, int nbits, uint8_t *bits);
    /* Codec 18 payload (kolmo_bwt_compress / kolmo_bwt_decompress contracts). */
    int (*c18_compress)(const uint8_t *in, uint8_t *out, size_t cap, int n, const indep_bwt_params *p, int threads);
    int (*c18_decompress)(const uint8_t *in, size_t in_size, uint8_t *out, int n, int threads);
    /* Codec 5 block, libbsc 3.4.0 layout (kolmo_bsc_compress / kolmo_bsc_decompress contracts). */
    int (*c5_compress)(const uint8_t *in, uint8_t *out, int n, int lzp_hash, int lzp_min, int coder, int threads);
    int (*c5_decompress)(const uint8_t *in, int in_size, uint8_t *out, int out_size, int threads);
} indep_impl;

extern const indep_impl indep_reference;   /* impl_ref.c: today's implementation */
const indep_impl *indep_candidate(void);   /* the implementation under test (INDEP_IMPL in the Makefile) */

/* ---- helpers shared by the tools (inputs.c) ---- */
uint64_t indep_fnv(const void *p, size_t n);                /* FNV-1a 64 */
uint64_t indep_fnv_i32(const int32_t *a, size_t n);         /* FNV-1a 64 of the int32 array as little-endian bytes */
uint64_t indep_splitmix(uint64_t *s);                       /* splitmix64 step */

/* Named deterministic inputs (COMPAT_SPEC 7.1). spec: "<kind>:<n>[:<seed>]". Returns a malloc'd buffer (n + 16
   bytes allocated) or NULL for an unknown kind. */
uint8_t *indep_make_input(const char *spec, int *n_out);
/* Range-coder vector `which` (0, 1, ...): bits, 12-bit probabilities of a 0, count, name; *bits NULL past the end. */
void indep_rc_case(int which, uint8_t **bits, uint16_t **probs, int *nbits, char *name, size_t name_size);

/* Independent oracle (oracle.c): suffix array by prefix doubling, written from the definition. 0 or -2. */
int indep_oracle_sa(const uint8_t *T, int32_t *SA, int32_t n);
/* BWT and aux indexes from a suffix array, by the definitions of COMPAT_SPEC 2.1 (U has n bytes, I (n-1)/r+1). */
void indep_oracle_bwt_from_sa(const uint8_t *T, const int32_t *SA, int32_t n, int32_t r, uint8_t *U, int32_t *I);
/* Inverse BWT from the primary index alone, by LF mapping (COMPAT_SPEC 2.2). 0, or -1 for an index out of range. */
int indep_oracle_unbwt(const uint8_t *U, int32_t n, int32_t index, uint8_t *T);
#endif
