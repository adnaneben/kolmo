/* Reference adapter: today's implementation (the libbsc- and libsais-derived files listed in NOTICE) behind the
   conformance interface. Apache-2.0, Kolmo contributors. This file only calls public entry points; it is the one
   file to delete or repoint when the derived sources are removed (COMPAT_SPEC.md 8.3). */
#include "indep.h"
#include "codecs/bwt_stream.h"
#include "algo/lzp.h"
#include "algo/qlfc.h"
#include "algo/sais/sais.h"
#include "algo/rangecoder.h"

static int ref_rc_encode(const uint8_t *bits, const uint16_t *probs, int nbits, uint8_t *out, int cap) {
    kolmo_rc c; rc_init_encoder(&c, out, cap);
    for (int i = 0; i < nbits; i++) {
        if (rc_check_eob(&c)) return KB_NOT_COMPRESSIBLE;
        rc_encode_bit(&c, bits[i] & 1, probs[i]);
    }
    return rc_finish_encoder(&c);
}
static int ref_rc_decode(const uint8_t *in, int in_size, const uint16_t *probs, int nbits, uint8_t *bits) {
    kolmo_rc c; rc_init_decoder(&c, in, in + in_size);
    for (int i = 0; i < nbits; i++) bits[i] = (uint8_t)rc_decode_bit(&c, probs[i]);
    return 0;
}
static int ref_c18_compress(const uint8_t *in, uint8_t *out, size_t cap, int n, const indep_bwt_params *p, int threads) {
    kolmo_bwt_params q = {p->lzp_hash, p->lzp_min, p->coder, p->index_log2, p->min_block, p->static_pct};
    return kolmo_bwt_compress(in, out, cap, n, &q, threads);
}

const indep_impl indep_reference = {
    "reference (libsais 2.12.1 / libbsc 3.4.0 derived)",
    NULL,                                   /* the libsais subset exposes no plain suffix array: the oracle stands in */
    kolmo_sais_bwt_aux, kolmo_sais_unbwt_aux,
    kolmo_lzp_compress, kolmo_lzp_decompress,
    kolmo_qlfc_compress_min, kolmo_qlfc_decompress,
    ref_rc_encode, ref_rc_decode,
    ref_c18_compress, kolmo_bwt_decompress,
    kolmo_bsc_compress, kolmo_bsc_decompress,
};
