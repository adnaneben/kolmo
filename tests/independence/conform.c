/* Round-trip, determinism and A/B harness for the block-sorting stages (docs/independence/BASELINE.md part 8).
   Apache-2.0, Kolmo contributors.

   usage: build/indep-conform [--exact] [--vectors FILE] [--quick] [--random N] [--hostile N] [--seed S] [--dump DIR]

   Runs the candidate implementation (indep_candidate(), chosen at build time with INDEP_IMPL) stage by stage. What is
   REQUIRED of a candidate in the default mode:
     - round trip: every stream the candidate's encoder writes decodes, with the candidate's decoder, to the input;
     - determinism: the encoder writes the same bytes at every thread count tried (1 to 16);
     - the suffix array and the forward/inverse BWT slots, when provided, compute the mathematical objects their
       slot defines (BASELINE 2.1-2.2): those are checked against the frozen hashes, which the oracle confirmed;
     - safe decoding: mutated streams never write past the output capacity and return a negative code or a valid size;
     - the cap contract of the codec 18 slot: a cap one byte below the size written is refused, nothing past it written.
   What is REPORTED (A/B against the reference, informational): total sizes per stage against the frozen vectors and,
   when the reference is linked, against random inputs; whether the bytes equal the reference's.
   --exact (or INDEP_EXACT=1) adds the old byte-identity requirement: encoder bytes equal to the vectors, both
   decoders reading each other's streams, same refusals on mutated streams. It is optional since the owner's scope
   change of 2026-12-13 (backward compatibility and byte identity are no longer required). */
#include "indep.h"
#include "vectors_common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef INDEP_NO_REF
static const indep_impl *REF = NULL;
#else
static const indep_impl *REF = &indep_reference;
#endif
static const indep_impl *C;
static long n_pass, n_fail, n_skip, n_same, n_diff;
static int quick, verbose, exact;
/* A/B size tally per stage: candidate bytes, reference bytes (from the vectors), records */
enum { S_LZP, S_QLFC, S_C18, S_C5, S_RC, S_N };
static const char *SNAME[S_N] = {"lzp", "qlfc", "c18", "c5", "rc"};
static double ab_cand[S_N], ab_ref[S_N]; static long ab_n[S_N];

#define FAIL(...) do { n_fail++; if (n_fail <= 60) { fprintf(stderr, "FAIL: "); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } } while (0)
#define PASS() (n_pass++)

static void *xmalloc(size_t n) { void *p = malloc(n ? n : 1); if (!p) { fprintf(stderr, "out of memory\n"); exit(2); } return p; }
static const char *kv(const char *line, const char *key) {
    char pat[32]; snprintf(pat, sizeof pat, " %s=", key);
    const char *p = strstr(line, pat); return p ? p + strlen(pat) : NULL;
}
static long kvl(const char *line, const char *key) { const char *v = kv(line, key); return v ? strtol(v, NULL, 10) : -999999; }
static uint64_t kvh(const char *line, const char *key) { const char *v = kv(line, key); return v ? strtoull(v, NULL, 16) : 0; }
static int threads_for(int n, int *th) {
    static const int big[] = {1, 4, 16}, mid[] = {1, 2, 3, 4, 5, 8, 10, 16}, small[] = {1, 4};
    if (quick || n < 65536) { memcpy(th, small, sizeof small); return 2; }
    if (n > 1200000) { memcpy(th, big, sizeof big); return 3; }
    memcpy(th, mid, sizeof mid); return 8;
}
static int hexeq(const char *line, const uint8_t *p, int n) {
    const char *h = kv(line, "hex"); if (!h) return 1;
    for (int i = 0; i < n; i++) { unsigned v; if (sscanf(h + 2 * i, "%2x", &v) != 1 || v != p[i]) return 0; }
    return h[2 * n] == 0 || h[2 * n] == '\n' || h[2 * n] == ' ';
}
static int canary_ok(const uint8_t *p, size_t from, size_t to) { for (size_t i = from; i < to; i++) if (p[i] != 0x5A) return 0; return 1; }

/* ---- per-input state ---- */
static char cur_spec[64]; static uint8_t *T; static int N;
static uint8_t *Ubwt; static int have_U;

static void load_input(const char *spec) {
    if (!strcmp(spec, cur_spec)) return;
    free(T); free(Ubwt); T = NULL; Ubwt = NULL; have_U = 0;
    snprintf(cur_spec, sizeof cur_spec, "%s", spec);
    T = indep_make_input(spec, &N);
}
static void oracle_U(void) {      /* the BWT bytes of T from the oracle (the QLFC vectors code the BWT of the input) */
    if (have_U) return;
    int32_t *SA = xmalloc(((size_t)N + 1) * 4), *I = xmalloc(((size_t)N / 2 + 2) * 4);
    Ubwt = xmalloc((size_t)N + 1);
    if (indep_oracle_sa(T, SA, N)) { fprintf(stderr, "oracle out of memory\n"); exit(2); }
    indep_oracle_bwt_from_sa(T, SA, N, 2, Ubwt, I);
    free(SA); free(I); have_U = 1;
}

/* Runs an encoder at every thread count: determinism is required, equality with the vector is tallied (and required
   with --exact). Returns the size of the stream left in o (> 0), or <= 0. */
typedef int (*enc_fn)(void *ctx, uint8_t *o, int threads);
static int run_encoder(int stage, const char *what, enc_fn f, void *ctx, uint8_t *o, uint8_t *first, const char *line, int n) {
    int th[8], nt = threads_for(n, th), rc0 = 0, want = (int)kvl(line, "rc");
    for (int k = 0; k < nt; k++) {
        int rc = f(ctx, o, th[k]);
        if (k == 0) { rc0 = rc; if (rc > 0) memcpy(first, o, (size_t)rc); continue; }
        if (rc != rc0 || (rc > 0 && memcmp(o, first, (size_t)rc))) { FAIL("%s: output at T%d differs from T1 (determinism)", what, th[k]); return -999; }
    }
    PASS();
    int same = rc0 == want && (rc0 <= 0 || (indep_fnv(first, (size_t)rc0) == kvh(line, "fnv") && hexeq(line, first, rc0)));
    if (same) n_same++; else n_diff++;
    if (exact && !same) FAIL("%s: rc %d (reference %d) or bytes differ from the reference (--exact)", what, rc0, want);
    if (rc0 > 0 || want > 0) { ab_cand[stage] += rc0 > 0 ? rc0 : n; ab_ref[stage] += want > 0 ? want : n; ab_n[stage]++; }
    if (rc0 > 0) memcpy(o, first, (size_t)rc0);
    return rc0;
}

static void rec_input(const char *line, const char *spec) {
    if (!T || N != kvl(line, "n") || indep_fnv(T, (size_t)N) != kvh(line, "fnv") || !hexeq(line, T, N)) FAIL("input %s: generator differs from the vector", spec);
    else PASS();
}
static void rec_sa(const char *line, const char *spec) {
    if (!C->sa) { n_skip++; return; }
    int th[8], nt = threads_for(N, th);
    int32_t *SA = xmalloc(((size_t)N + 1) * 4);
    for (int k = 0; k < nt; k++) {
        int r = C->sa(T, SA, N, th[k]);
        if (r != 0 || indep_fnv_i32(SA, (size_t)N) != kvh(line, "fnv")) FAIL("sa %s T%d: rc %d or not the suffix array", spec, th[k], r); else PASS();
    }
    free(SA);
}
static void rec_bwt(const char *line, const char *spec) {
    int r = (int)kvl(line, "r"), cnt = N > 0 ? (N - 1) / r + 1 : 1, th[8], nt = threads_for(N, th);
    int32_t *A = xmalloc(((size_t)N + 2) * 4), *I = xmalloc(((size_t)cnt + 1) * 4);
    uint8_t *U = xmalloc((size_t)N + 1), *D = xmalloc((size_t)N + 1);
    if (C->bwt_aux) {
        for (int k = 0; k < nt; k++) {
            int rc = C->bwt_aux(T, U, A, N, r, I, th[k]);
            int ok = rc == 0 && I[0] == kvl(line, "index") && cnt - 1 == kvl(line, "k") && indep_fnv(U, (size_t)N) == kvh(line, "u")
                     && indep_fnv_i32(I + 1, (size_t)cnt - 1) == kvh(line, "aux") && hexeq(line, U, N);
            if (!ok) FAIL("bwt %s r=%d T%d: rc %d, index %d (want %ld), bytes or aux indexes not the BWT of BASELINE 2.1", spec, r, th[k], rc, I[0], kvl(line, "index")); else PASS();
        }
        memcpy(D, T, (size_t)N);
        if (C->bwt_aux(D, D, A, N, r, I, 2) != 0 || indep_fnv(D, (size_t)N) != kvh(line, "u")) FAIL("bwt %s r=%d: in-place result differs", spec, r); else PASS();
    } else n_skip++;
    if (C->unbwt_aux) {
        int32_t *SA = xmalloc(((size_t)N + 1) * 4); indep_oracle_sa(T, SA, N); indep_oracle_bwt_from_sa(T, SA, N, r, U, I); free(SA);
        for (int k = 0; k < nt; k++) {
            memset(D, 0xAA, (size_t)N);
            int rc = C->unbwt_aux(U, D, A, N, r, I, th[k]);
            if (rc != 0 || memcmp(D, T, (size_t)N)) FAIL("unbwt_aux %s r=%d T%d: rc %d or bytes differ", spec, r, th[k], rc); else PASS();
        }
        if (N >= 1) {
            int32_t i0 = I[0];
            int rc = C->unbwt_aux(U, D, A, N, N, &i0, 1);
            if (rc != 0 || memcmp(D, T, (size_t)N)) FAIL("unbwt %s (primary index only): rc %d or bytes differ", spec, rc); else PASS();
            memcpy(D, U, (size_t)N);
            rc = C->unbwt_aux(D, D, A, N, r, I, 2);
            if (rc != 0 || memcmp(D, T, (size_t)N)) FAIL("unbwt_aux %s r=%d in place: rc %d or bytes differ", spec, r, rc); else PASS();
        }
    } else n_skip++;
    free(A); free(I); free(U); free(D);
}

typedef struct { const uint8_t *in; int n, a, b, c; const indep_bwt_params *P; size_t cap; } ectx;
static int e_lzp(void *x, uint8_t *o, int th) { ectx *e = x; return C->lzp_compress(e->in, o, e->n, e->a, e->b, th); }
static int e_qlfc(void *x, uint8_t *o, int th) { ectx *e = x; return C->qlfc_compress(e->in, o, e->n, e->a, e->b, th); }
static int e_c18(void *x, uint8_t *o, int th) { ectx *e = x; return C->c18_compress(e->in, o, e->cap, e->n, e->P, th); }
static int e_c5(void *x, uint8_t *o, int th) { ectx *e = x; return C->c5_compress(e->in, o, e->n, 15, 72, e->a, th); }

/* decodes s[0..sn) with the candidate (and, with --exact, with the reference too) at every thread count */
static void check_decode(int stage, const char *what, const uint8_t *s, int sn, const uint8_t *want, int n, int a, int b) {
    int th[8], nt = threads_for(n, th);
    uint8_t *d = xmalloc((size_t)n + 128);
    for (int pass = 0; pass < (exact && REF && C != REF ? 2 : 1); pass++) {
        const indep_impl *X = pass ? REF : C;
        for (int k = 0; k < (pass ? 1 : nt); k++) {
            memset(d, 0x5A, (size_t)n + 128);
            int r = stage == S_LZP ? X->lzp_decompress(s, sn, d, n, a, b, th[k]) : stage == S_QLFC ? X->qlfc_decompress(s, sn, d, n, a, th[k])
                  : stage == S_C18 ? X->c18_decompress(s, (size_t)sn, d, n, th[k]) : X->c5_decompress(s, sn, d, n, th[k]);
            int ok = (stage <= S_QLFC ? r == n : r == 0) && !memcmp(d, want, (size_t)n) && canary_ok(d, (size_t)n, (size_t)n + 128);
            if (!ok) FAIL("%s: %s decoder T%d: rc %d or bytes differ", what, pass ? "reference" : "candidate", th[k], r); else PASS();
        }
    }
    free(d);
}

static void rec_lzp(const char *line, const char *spec) {
    int h = (int)kvl(line, "h"), m = (int)kvl(line, "m"), rc = -999; char what[128];
    snprintf(what, sizeof what, "lzp %s h=%d m=%d", spec, h, m);
    uint8_t *o = xmalloc((size_t)N + 64), *f = xmalloc((size_t)N + 64);
    ectx e = {T, N, h, m, 0, NULL, 0};
    if (C->lzp_compress) rc = run_encoder(S_LZP, what, e_lzp, &e, o, f, line, N);
    else { n_skip++; if (REF) rc = REF->lzp_compress(T, o, N, h, m, 1); }
    if (C->lzp_decompress) { if (rc > 0) check_decode(S_LZP, what, o, rc, T, N, h, m); } else n_skip++;
    free(o); free(f);
}
static void rec_qlfc(const char *line, const char *spec) {
    int coder = (int)kvl(line, "coder"), minb = (int)kvl(line, "min"), rc = -999; char what[128];
    const char *src = kv(line, "src"); int bwt = !strncmp(src, "bwt", 3);
    if (bwt) oracle_U();
    const uint8_t *in = bwt ? Ubwt : T;
    snprintf(what, sizeof what, "qlfc %s src=%s coder=%d min=%d", spec, bwt ? "bwt" : "raw", coder, minb);
    uint8_t *o = xmalloc((size_t)N + 64), *f = xmalloc((size_t)N + 64);
    ectx e = {in, N, coder, minb, 0, NULL, 0};
    if (C->qlfc_compress) rc = run_encoder(S_QLFC, what, e_qlfc, &e, o, f, line, N);
    else { n_skip++; if (REF) rc = REF->qlfc_compress(in, o, N, coder, minb, 1); }
    if (C->qlfc_decompress) { if (rc > 0) check_decode(S_QLFC, what, o, rc, in, N, coder, 0); } else n_skip++;
    free(o); free(f);
}
static void rec_c18(const char *line, const char *spec) {
    int set = (int)kvl(line, "set"), rc = -999; char what[128];
    snprintf(what, sizeof what, "c18 %s set=%d", spec, set);
    size_t cap = (size_t)N + 64 + 4 * 256;
    uint8_t *o = xmalloc(cap + 64), *f = xmalloc(cap + 64);
    ectx e = {T, N, 0, 0, 0, &VEC_C18[set], cap};
    if (C->c18_compress) {
        rc = run_encoder(S_C18, what, e_c18, &e, o, f, line, N);
        if (rc > 0) {    /* cap contract (BASELINE 1.7): one byte below the size written is refused, nothing written past it */
            memset(f, 0x5A, cap + 64);
            int r3 = C->c18_compress(T, f, (size_t)rc - 1, N, &VEC_C18[set], 2);
            /* refused, or (static_pct > 0: the encoder picks between two streams) another stream that fits and decodes */
            int ok3 = canary_ok(f, (size_t)rc - 1, cap + 64) && r3 < rc;
            if (ok3 && r3 > 0) { uint8_t *d = xmalloc((size_t)N + 1); ok3 = C->c18_decompress && C->c18_decompress(f, (size_t)r3, d, N, 1) == 0 && !memcmp(d, T, (size_t)N); free(d); }
            if (!ok3) FAIL("%s: cap %d (one below the size) gives rc %d, writes past the cap, or does not decode", what, rc - 1, r3); else PASS();
        }
    } else { n_skip++; if (REF && N >= 2) rc = REF->c18_compress(T, o, cap, N, &VEC_C18[set], 1); }
    if (C->c18_decompress) { if (rc > 0) check_decode(S_C18, what, o, rc, T, N, 0, 0); } else n_skip++;
    free(o); free(f);
}
static void rec_c5(const char *line, const char *spec) {
    int coder = (int)kvl(line, "coder"), rc = -999; char what[128];
    snprintf(what, sizeof what, "c5 %s coder=%d", spec, coder);
    uint8_t *o = xmalloc((size_t)N + 64), *f = xmalloc((size_t)N + 64);
    ectx e = {T, N, coder, 0, 0, NULL, 0};
    if (C->c5_compress) rc = run_encoder(S_C5, what, e_c5, &e, o, f, line, N);
    else { n_skip++; if (REF) rc = REF->c5_compress(T, o, N, 15, 72, coder, 1); }
    if (C->c5_decompress) { if (rc > 0) check_decode(S_C5, what, o, rc, T, N, 0, 0); } else n_skip++;
    free(o); free(f);
}
static void rec_rc(const char *line, const char *name) {
    for (int c = 0; ; c++) {
        uint8_t *bits; uint16_t *probs; int nb; char nm[64];
        indep_rc_case(c, &bits, &probs, &nb, nm, sizeof nm);
        if (!bits) { FAIL("rc %s: unknown case", name); return; }
        if (strcmp(nm, name)) { free(bits); free(probs); continue; }
        int cap = nb * 2 + 64, want = (int)kvl(line, "rc"), r = -999;
        uint8_t *o = xmalloc((size_t)cap), *b2 = xmalloc((size_t)nb + 1);
        if (C->rc_encode) {
            r = C->rc_encode(bits, probs, nb, o, cap);
            int same = r == want && (r <= 0 || (indep_fnv(o, (size_t)r) == kvh(line, "fnv") && hexeq(line, o, r)));
            if (same) n_same++; else n_diff++;
            if (exact && !same) FAIL("rc %s: size %d (reference %d) or bytes differ (--exact)", name, r, want);
            if (r > 0) { ab_cand[S_RC] += r; ab_ref[S_RC] += want; ab_n[S_RC]++; }
        } else { n_skip++; if (REF) r = REF->rc_encode(bits, probs, nb, o, cap); }
        if (C->rc_decode) {
            if (r > 0) {
                memset(b2, 9, (size_t)nb + 1);
                int rd = C->rc_decode(o, r, probs, nb, b2);
                if (rd != 0 || memcmp(b2, bits, (size_t)nb)) FAIL("rc %s: decode differs", name); else PASS();
            }
        } else n_skip++;
        free(o); free(b2); free(bits); free(probs); return;
    }
}

static void run_vectors(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    char *line = NULL; size_t cap = 0; long nrec = 0, skipped_big = 0;
    while (getline(&line, &cap, f) > 0) {
        if (line[0] == '#' || line[0] == '\n') continue;
        char kind[16], spec[64];
        if (sscanf(line, "%15s %63s", kind, spec) != 2) continue;
        size_t L = strlen(line); if (L && line[L - 1] == '\n') line[L - 1] = 0;
        if (strcmp(kind, "rc")) {
            const char *c1 = strchr(spec, ':'); int n = c1 ? atoi(c1 + 1) : 0;
            if (quick && n > 1100000) { skipped_big++; continue; }
            load_input(spec);
            if (!T) { FAIL("unknown input %s", spec); continue; }
        }
        nrec++;
        if (!strcmp(kind, "input")) rec_input(line, spec);
        else if (!strcmp(kind, "sa")) rec_sa(line, spec);
        else if (!strcmp(kind, "bwt")) rec_bwt(line, spec);
        else if (!strcmp(kind, "lzp")) rec_lzp(line, spec);
        else if (!strcmp(kind, "qlfc")) rec_qlfc(line, spec);
        else if (!strcmp(kind, "c18")) rec_c18(line, spec);
        else if (!strcmp(kind, "c5")) rec_c5(line, spec);
        else if (!strcmp(kind, "rc")) rec_rc(line, spec);
        if (verbose) fprintf(stderr, "%s %s done\n", kind, spec);
    }
    free(line); fclose(f);
    printf("vectors: %ld records%s; encoder outputs equal to the reference: %ld, different: %ld\n", nrec,
           skipped_big ? " (--quick: inputs above 1.1 MB skipped)" : "", n_same, n_diff);
    for (int s = 0; s < S_N; s++)
        if (ab_n[s]) printf("  A/B %-4s %4ld streams: candidate %.0f bytes, reference %.0f bytes (%+.3f%%)\n", SNAME[s], ab_n[s],
                            ab_cand[s], ab_ref[s], ab_ref[s] > 0 ? 100.0 * (ab_cand[s] - ab_ref[s]) / ab_ref[s] : 0.0);
}

/* ---- randomized: round trip and determinism of the candidate; A/B sizes against the live reference ---- */
static uint64_t rs;
static uint64_t rnd(uint64_t m) { return m ? indep_splitmix(&rs) % m : 0; }
static void rt(int stage, const char *spec, const uint8_t *in, int n, int th, int a, int b, const indep_bwt_params *P, double *sz) {
    size_t cap = (size_t)n + 64 + 4 * 256;
    uint8_t *x = xmalloc(cap), *y = xmalloc(cap), *d = xmalloc((size_t)n + 128);
    int th2 = th == 1 ? 7 : 1, r1, r2;
    #define ENC(o, t) (stage == S_LZP ? C->lzp_compress(in, o, n, a, b, t) : stage == S_QLFC ? C->qlfc_compress(in, o, n, a, b, t) : C->c18_compress(in, o, cap, n, P, t))
    r1 = ENC(x, th); r2 = ENC(y, th2);
    #undef ENC
    if (r1 != r2 || (r1 > 0 && memcmp(x, y, (size_t)r1))) FAIL("random %s %s: T%d and T%d differ", SNAME[stage], spec, th, th2);
    else if (r1 > 0) {
        memset(d, 0x5A, (size_t)n + 128);
        int r = stage == S_LZP ? C->lzp_decompress(x, r1, d, n, a, b, th) : stage == S_QLFC ? C->qlfc_decompress(x, r1, d, n, a, th) : C->c18_decompress(x, (size_t)r1, d, n, th);
        int ok = (stage == S_C18 ? r == 0 : r == n) && !memcmp(d, in, (size_t)n) && canary_ok(d, (size_t)n, (size_t)n + 128);
        if (!ok) FAIL("random %s %s: round trip failed (rc %d)", SNAME[stage], spec, r); else PASS();
    } else PASS();
    sz[0] += r1 > 0 ? r1 : n;
    if (REF) {
        int rr = stage == S_LZP ? REF->lzp_compress(in, y, n, a, b, 1) : stage == S_QLFC ? REF->qlfc_compress(in, y, n, a, b, 1) : REF->c18_compress(in, y, cap, n, P, 1);
        sz[1] += rr > 0 ? rr : n;
        if (exact && (rr != r1 || (rr > 0 && memcmp(x, y, (size_t)rr)))) FAIL("random %s %s: bytes differ from the reference (--exact)", SNAME[stage], spec);
    }
    free(x); free(y); free(d);
}
static void run_random(int count) {
    static const char *kinds[] = {"random", "text", "binary", "lzp", "runs", "skew", "alpha", "period", "zero", "ramp"};
    static const int edges[] = {2, 3, 16, 17, 159, 160, 4095, 4096, 65535, 65536, 65537, 262143, 262144, 1048576};
    static const int mbs[] = {0, 65536, 262144, 1 << 20, 4 << 20};
    long before = n_fail; double sz[3][2] = {{0}};
    for (int c = 0; c < count; c++) {
        char spec[64]; int n;
        int s = rnd(4) == 0 ? edges[rnd(sizeof edges / sizeof edges[0])] : (int)(1u << rnd(quick ? 19 : 21)) + (int)rnd(1u << 16);
        snprintf(spec, sizeof spec, "%s:%d:%llu", kinds[rnd(10)], s, (unsigned long long)rnd(1000000));
        uint8_t *in = indep_make_input(spec, &n);
        int th = 1 + (int)rnd(16);
        if (C->bwt_aux && C->unbwt_aux) {
            int r = 1 << (1 + (int)rnd(18)), cnt = n ? (n - 1) / r + 1 : 1;
            uint8_t *u = xmalloc((size_t)n + 1), *d = xmalloc((size_t)n + 1);
            int32_t *A = xmalloc(((size_t)n + 2) * 4), *I = xmalloc(((size_t)cnt + 1) * 4), *I2 = xmalloc(((size_t)cnt + 1) * 4);
            uint8_t *u2 = xmalloc((size_t)n + 1);
            int x = C->bwt_aux(in, u, A, n, r, I, th), y = C->bwt_aux(in, u2, A, n, r, I2, 1);
            if (x || y || memcmp(u, u2, (size_t)n) || memcmp(I, I2, (size_t)cnt * 4)) FAIL("random bwt %s r=%d: T%d and T1 differ", spec, r, th);
            else if (C->unbwt_aux(u, d, A, n, r, I, th) != 0 || memcmp(d, in, (size_t)n)) FAIL("random unbwt %s r=%d T%d", spec, r, th);
            else PASS();
            if (REF && C != REF && C->bwt_aux != REF->bwt_aux) {      /* the BWT is unique: it must equal the reference's */
                REF->bwt_aux(in, u2, A, n, r, I2, 1);
                if (memcmp(u, u2, (size_t)n) || memcmp(I, I2, (size_t)cnt * 4)) FAIL("random bwt %s r=%d: not the reference's BWT", spec, r);
            }
            free(u); free(u2); free(d); free(A); free(I); free(I2);
        }
        if (C->lzp_compress && C->lzp_decompress) rt(S_LZP, spec, in, n, th, 10 + (int)rnd(13), 16 + (int)rnd(240), NULL, sz[0]);
        if (C->qlfc_compress && C->qlfc_decompress) rt(S_QLFC, spec, in, n, th, 1 + (int)rnd(2), mbs[rnd(5)], NULL, sz[1]);
        if (C->c18_compress && C->c18_decompress && n >= 2) {
            indep_bwt_params P = {rnd(3) ? 10 + (int)rnd(13) : 0, 0, 1 + (int)rnd(2), rnd(3) ? 0 : 1 + (int)rnd(20), mbs[rnd(5)], rnd(4) ? 0 : (int)rnd(5)};
            P.lzp_min = P.lzp_hash ? 16 + (int)rnd(240) : 0;
            rt(S_C18, spec, in, n, th, 0, 0, &P, sz[2]);
        }
        free(in);
    }
    printf("random: %d cases, %ld failures\n", count, n_fail - before);
    for (int s = 0; s < 3 && REF; s++)
        if (sz[s][1] > 0) printf("  A/B %-4s random inputs: candidate %.0f bytes, reference %.0f bytes (%+.3f%%)\n", SNAME[s], sz[s][0], sz[s][1], 100.0 * (sz[s][0] - sz[s][1]) / sz[s][1]);
}

/* ---- hostile input: the candidate's own streams, mutated ---- */
static int decode_one(const indep_impl *X, int which, const uint8_t *s, int sn, uint8_t *d, int n, int p1, int p2, int th) {
    switch (which) {
        case 0: return X->lzp_decompress(s, sn, d, n, p1, p2, th);
        case 1: return X->qlfc_decompress(s, sn, d, n, p1, th);
        case 2: return X->c18_decompress(s, (size_t)sn, d, n, th);
        default: return X->c5_decompress(s, sn, d, n, th);
    }
}
static void run_hostile(int streams) {
    static const char *names[] = {"lzp", "qlfc", "c18", "c5"};
    long before = n_fail, cases = 0, diffs = 0;
    for (int which = 0; which < 4; which++) {
        int has_dec = which == 0 ? C->lzp_decompress != NULL : which == 1 ? C->qlfc_decompress != NULL : which == 2 ? C->c18_decompress != NULL : C->c5_decompress != NULL;
        int has_enc = which == 0 ? C->lzp_compress != NULL : which == 1 ? C->qlfc_compress != NULL : which == 2 ? C->c18_compress != NULL : C->c5_compress != NULL;
        const indep_impl *E = has_enc ? C : REF;   /* a decoder-only candidate reads the reference's streams */
        if (!has_dec || !E) { n_skip++; continue; }
        for (int s = 0; s < streams; s++) {
            static const char *kinds[] = {"text", "binary", "lzp", "runs", "random"};
            char spec[64]; int n; snprintf(spec, sizeof spec, "%s:%d:%d", kinds[s % 5], 300 + (int)rnd(70000), s);
            uint8_t *in = indep_make_input(spec, &n);
            size_t cap = (size_t)n + 64 + 4 * 256;
            uint8_t *z = xmalloc(cap + 64), *m = xmalloc(cap + 64), *d1 = xmalloc((size_t)n + 256), *d2 = xmalloc((size_t)n + 256);
            int zn, p1 = 0, p2 = 0;
            if (which == 0) { p1 = 12 + s % 6; p2 = 16 + s % 50; zn = E->lzp_compress(in, z, n, p1, p2, 1); }
            else if (which == 1) { p1 = 1 + s % 2; zn = E->qlfc_compress(in, z, n, p1, 0, 1); }
            else if (which == 2) { indep_bwt_params P = {17, 96, 1 + s % 2, 0, 0, 0}; zn = E->c18_compress(in, z, cap, n, &P, 1); }
            else zn = E->c5_compress(in, z, n, 15, 72, 1 + s % 2, 1);
            for (int t = 0; t < 40 && zn > 0; t++) {
                int mn = zn, kind = (int)rnd(4);
                memcpy(m, z, (size_t)zn);
                if (kind == 0) { int k = 1 + (int)rnd(3); while (k--) m[rnd((uint64_t)zn)] ^= (uint8_t)(1 + rnd(255)); }
                else if (kind == 1) mn = (int)rnd((uint64_t)zn);
                else if (kind == 2) { int a = (int)rnd(32); for (int i = 0; i < a; i++) m[zn + i] = (uint8_t)rnd(256); mn = zn + a; m[rnd((uint64_t)zn)] ^= 0x80; }
                else m[rnd((uint64_t)(zn < 40 ? zn : 40))] = (uint8_t)rnd(256);   /* headers and block tables */
                int th = 1 + (int)rnd(4);
                memset(d1, 0x5A, (size_t)n + 256);
                int r1 = decode_one(C, which, m, mn, d1, n, p1, p2, th);
                cases++;
                int okret = which >= 2 ? r1 <= 0 : r1 <= n;
                if (!canary_ok(d1, (size_t)n, (size_t)n + 256) || !okret) { FAIL("hostile %s: wrote past the output or bad return %d", names[which], r1); continue; }
                PASS();
                if (exact && REF && C != REF) {   /* same format: same refusals (codec 18 outputs may differ, FORMAT 22.6) */
                    memset(d2, 0x5A, (size_t)n + 256);
                    int r2 = decode_one(REF, which, m, mn, d2, n, p1, p2, 1);
                    int a1 = which >= 2 ? r1 == 0 : r1 >= 0, a2 = which >= 2 ? r2 == 0 : r2 >= 0;
                    if (a1 != a2) FAIL("hostile %s: candidate %s, reference %s (--exact)", names[which], a1 ? "accepts" : "refuses", a2 ? "accepts" : "refuses");
                    else if (a1 && which != 2 && (r1 != r2 || memcmp(d1, d2, (size_t)(which >= 2 ? n : r1)))) FAIL("hostile %s: different output (--exact)", names[which]);
                    else if (a1 && which == 2 && memcmp(d1, d2, (size_t)n)) diffs++;
                }
            }
            free(in); free(z); free(m); free(d1); free(d2);
        }
    }
    if (C->bwt_aux && C->unbwt_aux) {   /* argument checks of the BWT slots (BASELINE 1.2, 6.1) */
        int n; uint8_t *t = indep_make_input("text:5000:1", &n), *u = xmalloc(5001), *d = xmalloc(5001);
        int32_t *A = xmalloc(5002 * 4), I[64], J[64];
        if (C->bwt_aux(t, u, A, n, 3, I, 1) != -1 || C->bwt_aux(t, u, A, n, 1, I, 1) != -1 || C->bwt_aux(t, u, A, -1, 2, I, 1) != -1
            || C->bwt_aux(NULL, u, A, n, 2, I, 1) != -1) FAIL("bwt_aux: bad arguments not refused with -1"); else PASS();
        if (C->bwt_aux(t, u, A, n, 512, I, 1) != 0) FAIL("bwt_aux: valid call failed");
        int cnt = (n - 1) / 512 + 1;
        static const int32_t bad[] = {0, -1, 5001, 0x7fffffff};
        for (int b = 0; b < 4; b++) for (int pos = 0; pos < cnt; pos += cnt - 1) {
            memcpy(J, I, sizeof J); J[pos] = bad[b];
            if (C->unbwt_aux(u, d, A, n, 512, J, 2) != -1) FAIL("unbwt_aux: index %d at %d accepted", bad[b], pos); else PASS();
        }
        if (C->unbwt_aux(u, d, A, n, 384, I, 1) != -1) FAIL("unbwt_aux: r = 384 accepted"); else PASS();
        int32_t z = 0;
        if (C->unbwt_aux(u, d, A, 0, 2, &z, 1) != 0) FAIL("unbwt_aux: n = 0 with I[0] = 0 refused"); else PASS();
        z = 1; if (C->unbwt_aux(u, d, A, 0, 2, &z, 1) != -1) FAIL("unbwt_aux: n = 0 with I[0] = 1 accepted"); else PASS();
        free(t); free(u); free(d); free(A);
    }
    printf("hostile: %ld mutated streams, %ld failures%s\n", cases, n_fail - before, diffs ? " (codec 18 outputs differing from the reference: allowed, FORMAT 22.6)" : "");
}

/* ---- dump codec 18 and LZP streams of the small vector inputs, for check_vectors.py (independent Python decoder) ---- */
static void run_dump(const char *dir) {
    const indep_impl *E = C->c18_compress ? C : REF, *L = C->lzp_compress ? C : REF;
    if (!E || !L) return;
    mkdir(dir, 0755);
    char path[512]; snprintf(path, sizeof path, "%s/manifest.txt", dir);
    FILE *man = fopen(path, "w"); if (!man) { fprintf(stderr, "cannot write %s\n", path); exit(2); }
    int files = 0;
    for (int v = 0; v < VEC_NINPUTS; v++) {
        int n; uint8_t *in = indep_make_input(VEC_INPUTS[v], &n);
        if (n > 70000 || n < 2) { free(in); continue; }
        snprintf(path, sizeof path, "%s/in%02d.bin", dir, v); FILE *f = fopen(path, "wb"); fwrite(in, 1, (size_t)n, f); fclose(f);
        size_t cap = (size_t)n + 64 + 4 * 256; uint8_t *o = xmalloc(cap);
        for (int p = 0; p < VEC_NC18; p++) {
            int r = E->c18_compress(in, o, cap, n, &VEC_C18[p], 1);
            if (r <= 0) continue;
            snprintf(path, sizeof path, "%s/c18_%02d_%d.bin", dir, v, p); f = fopen(path, "wb"); fwrite(o, 1, (size_t)r, f); fclose(f);
            fprintf(man, "c18 c18_%02d_%d.bin in%02d.bin %d\n", v, p, v, n); files++;
        }
        for (int p = 0; p < VEC_NLZP; p++) {
            int r = L->lzp_compress(in, o, n, VEC_LZP[p][0], VEC_LZP[p][1], 1);
            if (r <= 0) continue;
            snprintf(path, sizeof path, "%s/lzp_%02d_%d.bin", dir, v, p); f = fopen(path, "wb"); fwrite(o, 1, (size_t)r, f); fclose(f);
            fprintf(man, "lzp lzp_%02d_%d.bin in%02d.bin %d %d %d\n", v, p, v, n, VEC_LZP[p][0], VEC_LZP[p][1]); files++;
        }
        free(o); free(in);
    }
    fclose(man);
    printf("dump: %d streams in %s\n", files, dir);
}

int main(int argc, char **argv) {
    const char *vec = "tests/independence/vectors/v1.txt", *dump = NULL;
    int nrandom = 120, nhostile = 12; rs = 20261213; uint64_t seed0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--vectors") && i + 1 < argc) vec = argv[++i];
        else if (!strcmp(argv[i], "--quick")) quick = 1;
        else if (!strcmp(argv[i], "--exact")) exact = 1;
        else if (!strcmp(argv[i], "--verbose")) verbose = 1;
        else if (!strcmp(argv[i], "--random") && i + 1 < argc) nrandom = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--hostile") && i + 1 < argc) nhostile = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) rs = strtoull(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--dump") && i + 1 < argc) dump = argv[++i];
        else { fprintf(stderr, "usage: %s [--exact] [--vectors FILE] [--quick] [--random N] [--hostile N] [--seed S] [--dump DIR]\n", argv[0]); return 2; }
    }
    seed0 = rs;
    if (getenv("INDEP_EXACT") && getenv("INDEP_EXACT")[0] == '1') exact = 1;
    C = indep_candidate();
    printf("candidate: %s%s%s\n", C->name, REF ? "" : " (no live reference)", exact ? " [--exact: byte identity required]" : "");
    if (dump) { run_dump(dump); return 0; }
    run_vectors(vec);
    run_random(nrandom);
    run_hostile(nhostile);
    printf("check-independence: %ld passed, %ld failed, %ld skipped (stage not provided), seed %llu\n", n_pass, n_fail, n_skip, (unsigned long long)seed0);
    return n_fail ? 1 : 0;
}
