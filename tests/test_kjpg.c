/* kjpg (codec 52, src/codecs/kjpg.c) on the JPEG variants of tests/jpeg (benchmark/jpeg/make_variants.sh):
 *   test-kjpg tests/jpeg/X.jpg...
 * Every file must either be coded smaller and decode to the same bytes, or not be coded at all (return 0: the caller
 * keeps its normal coding). The files that must not be coded are listed below; every other file must be coded. A
 * coded stream is then cut short and damaged, and decoded with a wrong size: the decoder must return, with any result
 * (run under ASan/UBSan by `make check-kjpg`). Prints one line per file and exits 1 on the first failure. */
#include <stdio.h>
#include "../src/codecs/kjpg.c"

static const char *const not_coded[] = {     /* arithmetic coding, broken tables or frame, no scan data, not a JPEG */
    "arith_fallback.jpg", "damaged_dht.jpg", "damaged_sof_huge.jpg", "trunc_header.jpg", "garbage_only.jpg", NULL };

static uint8_t *readf(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(1); }
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)l + 1); if (!b || fread(b, 1, (size_t)l, f) != (size_t)l) { perror(p); exit(1); }
    fclose(f); *n = (size_t)l; return b;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: test-kjpg file.jpg...\n"); return 1; }
    size_t tin = 0, tout = 0; int coded = 0;
    for (int a = 1; a < argc; a++) {
        size_t n; uint8_t *b = readf(argv[a], &n);
        const size_t cap = n + n / 8 + 1024; uint8_t *o = malloc(cap), *r = malloc(n + 64);
        if (!o || !r) return 1;
        const char *nm = strrchr(argv[a], '/'); nm = nm ? nm + 1 : argv[a];
        int expect = 1; for (int i = 0; not_coded[i]; i++) if (!strcmp(nm, not_coded[i])) expect = 0;
        const size_t z = kjpg_compress(b, n, o, cap, KJPG_ENC_NEED(n));
        for (size_t k = 0; k <= n && k < 700; k++) { (void)kjpg_has_restart(b, k); (void)kjpg_q_ones(b, k); (void)kjpg_frame_need(b, k); }   /* the gates and the frame's figure on every short prefix */
        if (kjpg_q_ones(b, n) != !strncmp(nm, "q100", 4)) { printf("FAIL %s: all-ones quantisation gate\n", nm); return 1; }   /* q100.jpg, q100_rst.jpg and no other */
        if (kjpg_has_restart(b, n) != (strstr(nm, "rst") || !strcmp(nm, "no_eoi.jpg") || !strcmp(nm, "cmyk_adobe.jpg") || !strcmp(nm, "sips_q70.jpg"))) { printf("FAIL %s: restart gate\n", nm); return 1; }
        if (!expect) {
            if (z) { printf("FAIL %s: coded (%zu bytes), must be left to the normal path\n", nm, z); return 1; }
            printf("ok   %-32s %7zu  not coded (as expected)\n", nm, n);
        } else {
            if (!z || z >= n) { printf("FAIL %s: not coded smaller (%zu -> %zu)\n", nm, n, z); return 1; }
            memset(r, 0xA5, n + 64);
            if (!kjpg_need(o, z, n) || kjpg_decompress(o, z, r, n) || memcmp(r, b, n)) { printf("FAIL %s: does not decode to the input\n", nm); return 1; }
            for (int i = 0; i < 64; i++) if (r[n + i] != 0xA5) { printf("FAIL %s: wrote past the output\n", nm); return 1; }
            /* the working figure a frame declares: 132 bytes a block, the metadata and 11,873,640 bytes, whatever the
             * platform (the largest part's, for a file of several pictures). The figure from the file's own headers,
             * which the block coder asks for under a memory limit before the codec runs, is that with the whole file
             * for the metadata and the encoder's two copies of the file. */
            {
                kj_head h; const uint64_t dn = kjpg_need(o, z, n), fnd = kjpg_frame_need(b, n);
                if (kj_read_head(o, z, n, &h) || fnd != h.nblocks * 132 + 3 * (uint64_t)n + 11873640u
                    || (h.more ? dn < h.nblocks * 132 + h.nmeta + 11873640u : dn != h.nblocks * 132 + h.nmeta + 11873640u)) {
                    printf("FAIL %s: working figure (%llu from the stream, %llu from the headers)\n", nm, (unsigned long long)dn, (unsigned long long)fnd); return 1;
                }
            }
            /* same input, same bytes */
            uint8_t *o2 = malloc(cap); if (!o2) return 1;
            if (kjpg_compress(b, n, o2, cap, KJPG_ENC_NEED(n)) != z || memcmp(o, o2, z)) { printf("FAIL %s: two runs differ\n", nm); return 1; }
            free(o2);
            /* a capacity too small must be refused, not overrun (the route gives the codec the room of its bar and no
             * more, and the stream is given up where it passes it); exactly enough is enough */
            if (kjpg_compress(b, n, r, z - 1, KJPG_ENC_NEED(n)) || kjpg_compress(b, n, r, z / 2, KJPG_ENC_NEED(n)) || kjpg_compress(b, n, r, z / 8, KJPG_ENC_NEED(n)) || kjpg_compress(b, n, r, 0, KJPG_ENC_NEED(n))) {
                printf("FAIL %s: coded into less than its size\n", nm); return 1;
            }
            if (!(o2 = malloc(z)) || kjpg_compress(b, n, o2, z, KJPG_ENC_NEED(n)) != z || memcmp(o, o2, z)) { printf("FAIL %s: not coded into exactly its size\n", nm); return 1; }
            free(o2);
            /* hostile streams: cut short, damaged, wrong size */
            uint32_t s = 0x9E3779B9u ^ (uint32_t)n;
            for (int t = 0; t < 40; t++) {
                s = s * 1664525u + 1013904223u; const size_t at = (s >> 8) % z;
                s = s * 1664525u + 1013904223u; const uint8_t keep = o[at];
                switch (t & 3) {
                    case 0: (void)kjpg_decompress(o, at, r, n); break;
                    case 1: o[at] ^= (uint8_t)((s >> 16) | 1); (void)kjpg_decompress(o, z, r, n); o[at] = keep; break;
                    case 2: (void)kjpg_need(o, z, at); (void)kjpg_decompress(o, z, r, at < n ? at : n); break;
                    default: o[at % 12 < z ? at % 12 : 0] ^= (uint8_t)(1u << (s >> 29)); (void)kjpg_need(o, z, n); (void)kjpg_decompress(o, z, r, n); o[at % 12 < z ? at % 12 : 0] ^= (uint8_t)(1u << (s >> 29)); break;
                }
            }
            if (kjpg_decompress(o, z, r, n) || memcmp(r, b, n)) { printf("FAIL %s: the stream was not restored by the test\n", nm); return 1; }
            printf("ok   %-32s %7zu -> %7zu  (%.1f%%)%s\n", nm, n, z, 100.0 * (double)z / (double)n, o[1] & 2 ? "  early stop" : o[1] & 4 ? "  parts" : "");
            tin += n; tout += z; coded++;
        }
        free(b); free(o); free(r);
    }
    /* the route's direct-path test: only a block the fast LZ reference leaves at 95% or more (kjpg_try: asked before
     * the codec is run), with a stream at 78% of the reference or less */
    if (!kjpg_direct(780, 1000, 1000) || kjpg_direct(781, 1000, 1000) || !kjpg_direct(741, 950, 1000) || kjpg_direct(742, 950, 1000)
        || kjpg_direct(100, 949, 1000) || kjpg_direct(316, 394, 1680)) { printf("FAIL: kjpg_direct\n"); return 1; }
    if (!kjpg_try(950, 1000) || kjpg_try(949, 1000) || !kjpg_try(1000, 1000) || kjpg_try(394, 1680) || kjpg_try(7301, 7793)
        || !kjpg_try(5710, 5854)) { printf("FAIL: kjpg_try\n"); return 1; }
    /* the test lost on the first quarter (kjpg_lost): that quarter coded and the rest as it is under 92% of the
     * block; never when the reference coder failed or gained nothing, and never where kjpg_try could still pass */
    if (!kjpg_lost(16999, 25000, 100000) || kjpg_lost(17000, 25000, 100000) || kjpg_lost(0, 25000, 100000) || kjpg_lost(25000, 25000, 100000)
        || kjpg_lost(1, 100000, 100000) || !kjpg_lost(1, 25000, 100000) || kjpg_lost(27036, 27036, 108146)) { printf("FAIL: kjpg_lost\n"); return 1; }
    for (size_t n = KJPG_QUICK_MIN; n < (KJPG_QUICK_MIN << 4); n += n / 7 + 13)
        for (size_t q = n / 4, rq = 0; rq <= q; rq += q / 97 + 1)
            if (kjpg_lost(rq, q, n) && kjpg_try(rq + (n - q), n)) { printf("FAIL: kjpg_lost where kjpg_try passes (%zu %zu %zu)\n", rq, q, n); return 1; }
    printf("kjpg: %d files coded, %zu -> %zu bytes (%.1f%%)\n", coded, tin, tout, tin ? 100.0 * (double)tout / (double)tin : 0.0);
    return 0;
}
