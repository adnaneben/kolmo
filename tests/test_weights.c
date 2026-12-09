/* Weights lane (#133): ONNX and safetensors weights at levels 3 and 5 (core/compress.c, plan/parallel.c).
 *   - level 3 cuts ONNX into its tensors: float16 parts take level 2's route, float32 parts the FLOAT graph with level
 *     3's leaves; on safetensors float32 parts main's analysis runs first and its graph plan is kept, any other plan
 *     gives way to that FLOAT graph. It must never be larger than main's level 3, nor larger than level 2 by more
 *     than 0.5%;
 *   - a level-3 frame over 16 times smaller than its input is checked against main's level 3, the smaller kept;
 *   - level 5 is the smaller of main's level 5 and level 3's frame (main's on a tie): never larger than either;
 *   - inputs: float16 weights (narrow exponents, noisy mantissas); the same tensors each a 4 KiB block repeated (stock LZ
 *     codes the repeats across the block, the route's planes did not: the guard's case); float32 weights; float32
 *     holding small integers (level 2's route was larger than main's level 3 there), as ONNX and as safetensors;
 *   - every frame round trips and is the same at 1 and 4 threads. */
#include "../src/kolmo.c"
#include <stdio.h>

static uint64_t st = 0x9E3779B97F4A7C15ULL;
static uint64_t rv(void) { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return st; }
#define FAIL(...) do { fprintf(stderr, "test_weights: " __VA_ARGS__); fprintf(stderr, " (line %d)\n", __LINE__); return 1; } while (0)

typedef struct { uint8_t *p; size_t n, cap; } buf;
static void put(buf *b, const void *s, size_t n) { if (b->n + n > b->cap) { b->cap = (b->n + n) * 2; b->p = realloc(b->p, b->cap); } memcpy(b->p + b->n, s, n); b->n += n; }
static void put8(buf *b, unsigned v) { uint8_t x = (uint8_t)v; put(b, &x, 1); }
static void putv(buf *b, uint64_t v) { while (v >= 0x80) { put8(b, (unsigned)(v & 0x7F) | 0x80); v >>= 7; } put8(b, (unsigned)v); }
static void putlen(buf *b, unsigned field, const buf *m) { putv(b, (uint64_t)field << 3 | 2); putv(b, m->n); put(b, m->p, m->n); }

/* ModelProto { ir_version 7, graph { initializer { dims, data_type, raw_data } x k } }; es: element bytes (2: FLOAT16,
 * data_type 10; 4: FLOAT, 1) */
static buf mk_onnx(uint8_t *const *t, size_t cnt, int k, int es) {
    buf g = {0}, m = {0};
    for (int i = 0; i < k; i++) {
        buf x = {0}, raw = {0};
        put(&raw, t[i], cnt * (size_t)es);
        putv(&x, 1 << 3); putv(&x, cnt);                    /* dims */
        putv(&x, 2 << 3); putv(&x, es == 2 ? 10 : 1);       /* data_type */
        putlen(&x, 9, &raw);                                /* raw_data */
        putlen(&g, 5, &x); free(x.p); free(raw.p);
    }
    putv(&m, 1 << 3); putv(&m, 7);                          /* ir_version */
    putlen(&m, 7, &g); free(g.p);
    return m;
}

/* safetensors: {"wK": {"dtype": "F32", "shape": [cnt], "data_offsets": [a, b]}, ...}, the header padded to 8 bytes */
static buf mk_st(uint8_t *const *t, size_t cnt, int k) {
    buf h = {0}, m = {0}; char e[160]; size_t off = 0;
    put8(&h, '{');
    for (int i = 0; i < k; i++) {
        const int l = snprintf(e, sizeof e, "%s\"w%d\": {\"dtype\": \"F32\", \"shape\": [%zu], \"data_offsets\": [%zu, %zu]}", i ? ", " : "", i, cnt, off, off + 4 * cnt);
        put(&h, e, (size_t)l); off += 4 * cnt;
    }
    put8(&h, '}'); while (h.n % 8) put8(&h, ' ');
    const uint64_t hl = h.n; put(&m, &hl, 8); put(&m, h.p, h.n); free(h.p);
    for (int i = 0; i < k; i++) put(&m, t[i], 4 * cnt);
    return m;
}
static int64_t enc(const buf *f, int lv, int T, uint8_t **out) {
    kolmo_params p = {0}; kolmo_params_for_level(lv, &p); p.threads = T;
    const size_t cap = f->n + f->n / 4 + (1 << 20); *out = malloc(cap);
    return *out ? kolmo_compress(f->p, f->n, *out, cap, &p) : -1;
}
/* main's coding of level lv (no weights choice and no level-3 route, as when nested) */
static int64_t stock(const buf *f, int lv) {
    kolmo_params p = {0}; kolmo_params_for_level(lv, &p); p.threads = 1;
    const size_t cap = f->n + f->n / 4 + (1 << 20); uint8_t *o = malloc(cap); if (!o) return -1;
    kw_l2_nest = 1; kw_l3_off = 1; const int64_t z = compress_impl(f->p, -1, f->n, o, -1, cap, &p); kw_l2_nest = 0; kw_l3_off = 0;
    free(o); return z;
}
/* level 3's own coding (the guard skipped) */
static int64_t own3(const buf *f) {
    kolmo_params p = {0}; kolmo_params_for_level(3, &p); p.threads = 1;
    const size_t cap = f->n + f->n / 4 + (1 << 20); uint8_t *o = malloc(cap); if (!o) return -1;
    kw_l2_nest = 1; const int64_t z = compress_impl(f->p, -1, f->n, o, -1, cap, &p); kw_l2_nest = 0;
    free(o); return z;
}
static int roundtrip(const buf *f, const uint8_t *z, int64_t zn) {
    uint8_t *d = malloc(f->n + 1); if (!d) return 0;
    const int ok = zn > 0 && kolmo_decompress(z, (size_t)zn, d, f->n, 2) == (int64_t)f->n && !memcmp(d, f->p, f->n);
    free(d); return ok;
}
static int check(const char *name, const buf *f) {
    uint8_t *z1, *z4, *zl2, *z5, *z54;
    const int64_t a = enc(f, 3, 1, &z1), b = enc(f, 3, 4, &z4), l2 = enc(f, 2, 1, &zl2), c = enc(f, 5, 1, &z5), d = enc(f, 5, 4, &z54);
    const int64_t s3 = stock(f, 3), s5 = stock(f, 5), o3 = own3(f);
    if (a <= 0 || b != a || memcmp(z1, z4, (size_t)a)) FAIL("%s: level 3 at 1 and 4 threads differ (%lld, %lld)", name, (long long)a, (long long)b);
    if (c <= 0 || d != c || memcmp(z5, z54, (size_t)c)) FAIL("%s: level 5 at 1 and 4 threads differ (%lld, %lld)", name, (long long)c, (long long)d);
    if (!roundtrip(f, z1, a) || !roundtrip(f, zl2, l2) || !roundtrip(f, z5, c)) FAIL("%s: round trip", name);
    if (a > s3) FAIL("%s: level 3 %lld is larger than main's %lld", name, (long long)a, (long long)s3);
    if (a > l2 + l2 / 200) FAIL("%s: level 3 %lld is over 0.5%% larger than level 2 %lld", name, (long long)a, (long long)l2);
    if (a != (o3 * 16 < (int64_t)f->n && s3 < o3 ? s3 : o3)) FAIL("%s: level 3 %lld, its route %lld, main's %lld", name, (long long)a, (long long)o3, (long long)s3);
    if (c != (o3 < s5 ? o3 : s5)) FAIL("%s: level 5 %lld, main's %lld, level 3's route %lld: the smaller was expected", name, (long long)c, (long long)s5, (long long)o3);
    printf("test_weights: %-12s %zu bytes: level 2 %lld, level 3 %lld (route %lld, main's %lld), level 5 %lld (main's %lld)\n",
           name, f->n, (long long)l2, (long long)a, (long long)o3, (long long)s3, (long long)c, (long long)s5);
    free(z1); free(z4); free(zl2); free(z5); free(z54);
    return 0;
}

int main(void) {
    enum { N = 1536 << 10 };   /* elements per tensor */
    uint8_t *t[2] = {malloc(4 * (size_t)N), malloc(4 * (size_t)N)};
    /* float16 weights: |w| in [2^-8, 2^-3), random sign and mantissa */
    for (int k = 0; k < 2; k++) for (size_t i = 0; i < N; i++) {
        const uint64_t r = rv(); const uint16_t u = (uint16_t)(((r >> 40) & 1) << 15 | (7 + r % 5) << 10 | ((r >> 8) & 0x3FF));
        memcpy(t[k] + 2 * i, &u, 2);
    }
    buf w = mk_onnx(t, N, 2, 2);
    for (int k = 0; k < 2; k++) for (size_t i = 2048; i < N; i++) memcpy(t[k] + 2 * i, t[k] + 2 * (i % 2048), 2);   /* 4 KiB repeated */
    buf r = mk_onnx(t, N, 2, 2);
    /* float32 weights: |w| in [2^-9, 2^-3) */
    for (int k = 0; k < 2; k++) for (size_t i = 0; i < N / 2; i++) {
        const uint64_t q = rv(); const uint32_t u = (uint32_t)(((q >> 40) & 1) << 31 | (118 + q % 6) << 23 | ((q >> 8) & 0x7FFFFF));
        memcpy(t[k] + 4 * i, &u, 4);
    }
    buf f = mk_onnx(t, N / 2, 2, 4), fs = mk_st(t, N / 2, 2);
    /* float32 holding integers in [-128, 128) */
    for (int k = 0; k < 2; k++) for (size_t i = 0; i < N / 2; i++) {
        const float v = (float)((int)(rv() % 256) - 128); memcpy(t[k] + 4 * i, &v, 4);
    }
    buf g = mk_onnx(t, N / 2, 2, 4), gs = mk_st(t, N / 2, 2);
    if (check("f16", &w) || check("f16-repeats", &r) || check("f32", &f) || check("f32-integers", &g) || check("st-f32", &fs)
        || check("st-f32-int", &gs)) return 1;
    free(t[0]); free(t[1]); free(w.p); free(r.p); free(f.p); free(g.p); free(fs.p); free(gs.p);
    printf("test_weights: ok\n");
    return 0;
}
