/* libFuzzer target: the columnar route (codec 57, src/codecs/kcol.c) and Snappy (src/algo/snappy.c).
 * Each input is used three ways: as a column layout given to kc_inverse (the output size from its first 3 bytes,
 * the layout after them), as a Parquet file given to kc_transform (which decodes its own layout and compares), and
 * as a Snappy stream given to snp_decompress, whose output, when it decodes, is compressed again in every variant
 * and must decode back. Built like fuzz_codecs (includes src/kolmo.c, KOLMO_FUZZ_NO_CM). */
#include "kolmo.c"
#define CAP (8u << 20)
int LLVMFuzzerTestOneInput(const uint8_t *in, size_t n) {
    if (n > CAP) return 0;
    if (n >= 3) {
        size_t raw = (size_t)in[0] | (size_t)in[1] << 8 | (size_t)(in[2] & 31) << 16;
        uint8_t *o = malloc(raw ? raw : 1);
        if (o) { (void)kc_inverse(in + 3, n - 3, o, raw); free(o); }
    }
    {   /* a Parquet input: its layout, then damaged copies of the layout (a field, a length, a byte of a stream) */
        (void)kc_probe(in, n);                                  /* the footer-only gate reads untrusted footers too */
        size_t tn = 0; kc_stats st; uint8_t *t = kc_transform(in, n, &tn, &st);
        uint8_t *o = t ? malloc(n) : NULL, *c = t ? malloc(tn) : NULL;
        if (o && c) {
            uint64_t h = 0x9e3779b97f4a7c15ull ^ n;
            for (size_t i = 0; i < n; i += 61) h = (h ^ in[i]) * 0x100000001b3ull;
            if (kc_inverse(t, tn, o, n) || memcmp(o, in, n)) __builtin_trap();   /* the layout rebuilds the file */
            for (int k = 0; k < 16; k++) {
                memcpy(c, t, tn); h = h * 6364136223846793005ull + 1442695040888963407ull;
                size_t at = (size_t)(h >> 20) % (k < 8 ? (tn < 64 ? tn : 64) : tn);
                c[at] ^= (uint8_t)(1 + (h >> 8) % 255);
                (void)kc_inverse(c, tn, o, n);
                (void)kc_inverse(c, tn - (size_t)(h >> 40) % (tn < 16 ? tn : 16), o, n);
            }
        }
        free(o); free(c); if (t) kc_free_layout(t, tn);
    }
    {
        size_t hl; int64_t L = snp_length(in, n, &hl);
        if (L >= 0 && L <= (int64_t)(4 * n + 64)) {
            uint8_t *d = malloc((size_t)L + 1), *z = malloc(snp_bound((size_t)L)), *r = malloc((size_t)L + 1);
            if (d && z && r && snp_decompress(in, n, d, (size_t)L) == L)
                for (int v = 0; v < SNP_NVAR; v++) {
                    size_t zl = snp_compress(d, (size_t)L, z, v);
                    if (zl > snp_bound((size_t)L) || snp_decompress(z, zl, r, (size_t)L) != L || memcmp(r, d, (size_t)L)) __builtin_trap();
                }
            free(d); free(z); free(r);
        }
    }
    return 0;
}
