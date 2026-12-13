/* Weights lane (#133): the tensor route of level 2 (plan/meta.c MK_L2R, plan/parallel.c, core/compress.c).
 *   - the cut at level 2 marks float16 and bfloat16 safetensors parts for the route, and no float32 part; a file with no
 *     marked part is cut as at the other levels (main's level 2); ONNX is not cut at any level (one part);
 *   - on every input level 3 is never larger than level 2 by more than 0.5% (no inversion where the route runs);
 *   - level 2 frames are the same at 1 and 4 threads, and every frame round trips;
 *   - inputs: float16, bfloat16 and float32 safetensors weights, float32 holding small integers, and float16 ONNX;
 *   - the #133 review case: a float16 tensor at 1 MiB blocks whose three 64 KiB slices per block are varied and whose
 *     bytes between them are one 4 KiB block repeated (or zeros): level 2 is within 16 bytes of the same bytes declared
 *     I16 (not routed, main's coding). With the slices alone deciding, it was 3.7x and 1.6x.
 *   - the header readers stop at the end of the input: GGUF key and tensor-name lengths with 8 to 11 bytes left (the
 *     fuzz_weights crash of PR #151, fuzz/regressions/fuzz_weights) and a zip64 locator in a 52-55 byte zip, each cut at
 *     every setting with its last byte against an unmapped page (a read past the end faults without the sanitizers). */
#include "../src/kolmo.c"
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

static uint64_t st = 0x9E3779B97F4A7C15ULL;
static uint64_t rv(void) { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return st; }
#define FAIL(...) do { fprintf(stderr, "test_weights: " __VA_ARGS__); fprintf(stderr, " (line %d)\n", __LINE__); return 1; } while (0)

typedef struct { uint8_t *p; size_t n, cap; } buf;
static void put(buf *b, const void *s, size_t n) { if (b->n + n > b->cap) { b->cap = (b->n + n) * 2; b->p = realloc(b->p, b->cap); } memcpy(b->p + b->n, s, n); b->n += n; }
static void put8(buf *b, unsigned v) { uint8_t x = (uint8_t)v; put(b, &x, 1); }
static void putv(buf *b, uint64_t v) { while (v >= 0x80) { put8(b, (unsigned)(v & 0x7F) | 0x80); v >>= 7; } put8(b, (unsigned)v); }
static void putlen(buf *b, unsigned field, const buf *m) { putv(b, (uint64_t)field << 3 | 2); putv(b, m->n); put(b, m->p, m->n); }

/* ModelProto { ir_version 7, graph { initializer { dims, data_type FLOAT16, raw_data } x k } } */
static buf mk_onnx(uint8_t *const *t, size_t cnt, int k) {
    buf g = {0}, m = {0};
    for (int i = 0; i < k; i++) {
        buf x = {0}, raw = {0};
        put(&raw, t[i], cnt * 2);
        putv(&x, 1 << 3); putv(&x, cnt);                    /* dims */
        putv(&x, 2 << 3); putv(&x, 10);                     /* data_type */
        putlen(&x, 9, &raw);                                /* raw_data */
        putlen(&g, 5, &x); free(x.p); free(raw.p);
    }
    putv(&m, 1 << 3); putv(&m, 7);                          /* ir_version */
    putlen(&m, 7, &g); free(g.p);
    return m;
}

/* safetensors: {"wK": {"dtype": DT, "shape": [cnt], "data_offsets": [a, b]}, ...}, the header padded to 8 bytes; es:
 * element bytes */
static buf mk_st(uint8_t *const *t, size_t cnt, int k, const char *dt, int es) {
    buf h = {0}, m = {0}; char e[160]; size_t off = 0;
    put8(&h, '{');
    for (int i = 0; i < k; i++) {
        const int l = snprintf(e, sizeof e, "%s\"w%d\": {\"dtype\": \"%s\", \"shape\": [%zu], \"data_offsets\": [%zu, %zu]}", i ? ", " : "", i, dt, cnt, off, off + (size_t)es * cnt);
        put(&h, e, (size_t)l); off += (size_t)es * cnt;
    }
    put8(&h, '}'); while (h.n % 8) put8(&h, ' ');
    const uint64_t hl = h.n; put(&m, &hl, 8); put(&m, h.p, h.n); free(h.p);
    for (int i = 0; i < k; i++) put(&m, t[i], (size_t)es * cnt);
    return m;
}
static int64_t enc(const buf *f, int lv, int T, uint8_t **out) {
    kolmo_params p = {0}; kolmo_params_for_level(lv, &p); p.threads = T;
    const size_t cap = f->n + f->n / 4 + (1 << 20); *out = malloc(cap);
    return *out ? kolmo_compress(f->p, f->n, *out, cap, &p) : -1;
}
static int roundtrip(const buf *f, const uint8_t *z, int64_t zn) {
    uint8_t *d = malloc(f->n + 1); if (!d) return 0;
    const int ok = zn > 0 && kolmo_decompress(z, (size_t)zn, d, f->n, 2) == (int64_t)f->n && !memcmp(d, f->p, f->n);
    free(d); return ok;
}
/* the parts of the level-2 cut marked for the route, and the number of parts */
static int routed(const buf *f, uint32_t *nseg) {
    enum { M = 64 }; uint64_t ss[M], se[M]; uint32_t kd[M] = {0}; int r = 0;
    *nseg = meta_segments_x(f->p, f->n, ss, se, kd, M, MT_EXE_MIN, 1);
    for (uint32_t g = 0; g < *nseg; g++) if ((kd[g] & 0xFF) >= MK_TENSOR && (kd[g] & MK_L2R)) r++;
    return r;
}
static int check(const char *name, const buf *f, int want_routed, int want_cut) {
    uint8_t *z2, *z24, *z3;
    const int64_t a = enc(f, 2, 1, &z2), b = enc(f, 2, 4, &z24), c = enc(f, 3, 1, &z3);
    uint32_t ns; const int r = routed(f, &ns);
    if ((r > 0) != want_routed) FAIL("%s: %d parts marked for the route", name, r);
    if (want_cut >= 0 && (ns > 1) != want_cut) FAIL("%s: level 2 cut it into %u parts", name, ns);
    if (a <= 0 || b != a || memcmp(z2, z24, (size_t)a)) FAIL("%s: level 2 at 1 and 4 threads differ (%lld, %lld)", name, (long long)a, (long long)b);
    if (!roundtrip(f, z2, a) || !roundtrip(f, z3, c)) FAIL("%s: round trip", name);
    if (c > a + a / 200 && c - a > 16) FAIL("%s: level 3 %lld is over 0.5%% larger than level 2 %lld", name, (long long)c, (long long)a);
    printf("test_weights: %-10s %zu bytes: %d routed parts, level 2 %lld, level 3 %lld\n", name, f->n, r, (long long)a, (long long)c);
    free(z2); free(z24); free(z3);
    return 0;
}

/* level 2 at block size B, one thread */
static int64_t enc_b(const buf *f, uint32_t B) {
    kolmo_params p = {0}; kolmo_params_for_level(2, &p); p.threads = 1; p.block = B;
    const size_t cap = f->n + f->n / 4 + (1 << 20); uint8_t *o = malloc(cap); if (!o) return -1;
    const int64_t z = kolmo_compress(f->p, f->n, o, cap, &p); const int ok = roundtrip(f, o, z); free(o); return ok ? z : -1;
}
static int review_case(void) {
    enum { NE = 4u << 20, B = 1u << 20 }; uint8_t *t = malloc(2 * (size_t)NE); uint16_t rep16[2048];
    for (int i = 0; i < 2048; i++) { const uint64_t r = rv(); rep16[i] = (uint16_t)(((r >> 40) & 1) << 15 | (7 + r % 5) << 10 | ((r >> 8) & 0x3FF)); }
    /* between the slices: 0 a 4 KiB unit repeated, 1 zeros, 2 one value, 3-6 a varied unit of 7, 33, 4097 or 65537 bytes
     * repeated (distances that are not multiples of the element or of 32 bytes) */
    static const char *const nm[] = {"repeats", "zeros", "one value", "period 7", "period 33", "period 4097", "period 65537"};
    static const size_t per[] = {0, 0, 0, 7, 33, 4097, 65537};
    for (int pat = 0; pat < 7; pat++) {
        for (size_t i = 0; i < NE; i++) { const uint16_t v = pat ? 0 : rep16[i % 2048]; memcpy(t + 2 * i, &v, 2); }
        if (pat == 2) memset(t, 0x3C, 2 * (size_t)NE);
        if (per[pat]) { for (size_t i = 0; i < per[pat]; i++) t[i] = (uint8_t)rv(); for (size_t i = per[pat]; i < 2 * (size_t)NE; i++) t[i] = t[i - per[pat]]; }
        buf x = mk_st(&t, NE, 1, "F16", 2); const size_t hdr = x.n - 2 * (size_t)NE; free(x.p);
        for (size_t bs = 0; bs < hdr + 2 * (size_t)NE; bs += B) {   /* the slices kw_route_block codes plainly, in each block */
            const size_t len = bs + B <= hdr + 2 * (size_t)NE ? B : hdr + 2 * (size_t)NE - bs, sn = 64u << 10; if (len < 256u << 10) continue;
            const size_t off[3] = {bs, bs + (((len - sn) / 2) & ~(size_t)63), bs + len - sn};
            for (int k = 0; k < 3; k++) for (size_t j = off[k]; j < off[k] + sn; j += 2) if (j >= hdr && j - hdr + 2 <= 2 * (size_t)NE) {
                const uint64_t r = rv(); const uint16_t v = (uint16_t)(((r >> 40) & 1) << 15 | (7 + r % 5) << 10 | ((r >> 8) & 0x3FF));
                memcpy(t + j - hdr, &v, 2);
            }
        }
        buf f = mk_st(&t, NE, 1, "F16", 2), g = mk_st(&t, NE, 1, "I16", 2);
        const int64_t a = enc_b(&f, B), m = enc_b(&g, B);
        if (a <= 0 || m <= 0) FAIL("review case %d: coding or round trip", pat);
        if (a > m + 16) FAIL("review case %d: level 2 %lld, main's coding %lld", pat, (long long)a, (long long)m);
        printf("test_weights: review %-11s level 2 %lld, main's coding %lld\n", nm[pat], (long long)a, (long long)m);
        free(f.p); free(g.p);
    }
    free(t);
    /* the anchors of level 2's repeat probe: the NEON kernel and the C loop agree */
    uint8_t q[65 * 64];
    for (size_t i = 0; i < sizeof q; i++) q[i] = (uint8_t)(i % 7 == 0 ? rv() : i % 5 ? 0x3C : rv() & 3);
    for (size_t o = 0; o + 65 <= sizeof q; o++) {
        kolmo_force_c = 0; const uint64_t x = kw_anchors64(q + o); kolmo_force_c = 1; const uint64_t y = kw_anchors64(q + o); kolmo_force_c = 0;
        if (x != y) FAIL("repeat probe anchors at %zu: %016llx, C %016llx", o, (unsigned long long)x, (unsigned long long)y);
    }
    return 0;
}

/* the cut of s[0..n) at settings 0-5 with the input's last byte just before an unmapped page */
static int guarded_cut(const char *name, const uint8_t *s, size_t n) {
    const size_t pg = (size_t)sysconf(_SC_PAGESIZE); if (n > pg) FAIL("%s: input larger than a page", name);
    uint8_t *m = mmap(NULL, 2 * pg, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (m == MAP_FAILED || mprotect(m + pg, pg, PROT_NONE)) FAIL("%s: guard page", name);
    uint8_t *d = m + pg - n; memcpy(d, s, n);
    enum { M = 64 }; uint64_t ss[M], se[M]; uint32_t kd[M];
    for (int rt = 0; rt <= 5; rt++) {
        const uint32_t k = meta_segments_x(d, n, ss, se, kd, M, MT_EXE_MIN, rt);
        if (!k || se[k - 1] != n) FAIL("%s: cut at setting %d", name, rt);
    }
    munmap(m, 2 * pg);
    return 0;
}
static int header_bounds(void) {
    uint8_t g[66] = {'G', 'G', 'U', 'F', 3};   /* version 3, 1 tensor, 2 keys of length 0 and type u32, 10 bytes left */
    g[8] = 1; g[16] = 2; for (int i = 0; i < 2; i++) g[24 + 16 * i + 8] = 4;
    if (guarded_cut("gguf tensor name, 10 bytes left", g, sizeof g)) return 1;
    g[16] = 3;                                  /* a third key in those 10 bytes */
    if (guarded_cut("gguf key, 10 bytes left", g, sizeof g)) return 1;
    uint8_t z[54] = {'P', 'K', 3, 4};          /* an end record with a zip64 count, its locator pointing 2 bytes before the end */
    memcpy(z + 32, "PK\5\6", 4); z[42] = z[43] = 0xFF; memcpy(z + 12, "PK\6\7", 4); z[20] = 52;
    return guarded_cut("zip64 locator in 54 bytes", z, sizeof z);
}

int main(void) {
    if (header_bounds()) return 1;
    enum { N = 1536 << 10 };   /* elements per tensor */
    uint8_t *t[2] = {malloc(4 * (size_t)N), malloc(4 * (size_t)N)};
    /* float16 weights: |w| in [2^-8, 2^-3), random sign and mantissa */
    for (int k = 0; k < 2; k++) for (size_t i = 0; i < N; i++) {
        const uint64_t r = rv(); const uint16_t u = (uint16_t)(((r >> 40) & 1) << 15 | (7 + r % 5) << 10 | ((r >> 8) & 0x3FF));
        memcpy(t[k] + 2 * i, &u, 2);
    }
    buf h = mk_st(t, N, 2, "F16", 2), o = mk_onnx(t, N, 2);
    /* bfloat16 weights: |w| in [2^-9, 2^-3) */
    for (int k = 0; k < 2; k++) for (size_t i = 0; i < N; i++) {
        const uint64_t r = rv(); const uint16_t u = (uint16_t)(((r >> 40) & 1) << 15 | (118 + r % 6) << 7 | ((r >> 8) & 0x7F));
        memcpy(t[k] + 2 * i, &u, 2);
    }
    buf bf = mk_st(t, N, 2, "BF16", 2);
    /* float32 weights: |w| in [2^-9, 2^-3) */
    for (int k = 0; k < 2; k++) for (size_t i = 0; i < N / 2; i++) {
        const uint64_t q = rv(); const uint32_t u = (uint32_t)(((q >> 40) & 1) << 31 | (118 + q % 6) << 23 | ((q >> 8) & 0x7FFFFF));
        memcpy(t[k] + 4 * i, &u, 4);
    }
    buf f = mk_st(t, N / 2, 2, "F32", 4);
    /* float32 holding integers in [-128, 128) */
    for (int k = 0; k < 2; k++) for (size_t i = 0; i < N / 2; i++) {
        const float v = (float)((int)(rv() % 256) - 128); memcpy(t[k] + 4 * i, &v, 4);
    }
    buf g = mk_st(t, N / 2, 2, "F32", 4);
    if (check("st-f16", &h, 1, -1) || check("st-bf16", &bf, 1, -1) || check("st-f32", &f, 0, -1) || check("st-f32-int", &g, 0, -1)
        || check("onnx-f16", &o, 0, 0) || review_case()) return 1;
    free(t[0]); free(t[1]); free(h.p); free(o.p); free(bf.p); free(f.p); free(g.p);
    printf("test_weights: ok\n");
    return 0;
}
