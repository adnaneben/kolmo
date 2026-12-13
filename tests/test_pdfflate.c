/* Tests for src/algo/pdfflate.c: the PDF FlateDecode rebuild.
 *   - the fixtures (tests/pdfflate/zlib_settings.pdf: streams made by zlib at six settings; zlib_strategies.pdf: the
 *     strategies and stored blocks, written by tests/pdfflate/make_fixtures.py) rebuild every stream and the inverse
 *     returns the file exactly;
 *   - the gate, the settings mask, the layout budget and the keep-smaller trial leave streams verbatim as documented;
 *   - random buffers that contain "stream" keywords and zlib-like headers round-trip exactly;
 *   - damaged recipes and bodies fail cleanly (no crash, no hang); the sanitizer build checks memory.
 * Built with -DPDFD_CHECK (the Makefile does): the encoder verifies that every run leaves its hash heads cleared. */
#include "algo/pdfflate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); fails++; } } while (0)

static uint64_t rng = 88172645463325252ull;
static uint32_t rnd32(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint32_t)rng; }

static uint8_t *read_file(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    uint8_t *b;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    b = malloc(*n + 1);
    if (!b || fread(b, 1, *n, f) != *n) { free(b); fclose(f); return NULL; }
    fclose(f);
    return b;
}

/* forward, inverse, compare; returns the number of rebuilt streams or -1 */
static kolmo_pdfd_opts g_opts = {.min_comp = 64};
static int roundtrip(const uint8_t *in, size_t n, const char *what, kolmo_pdfd_stats *st_out) {
    uint8_t *o = NULL, *r = NULL;
    size_t on = 0, rn = 0;
    kolmo_pdfd_stats st;
    int ok = 1;
    memset(&st, 0, sizeof st);
    if (kolmo_pdfd_forward(in, n, &g_opts, &o, &on, &st) != 0) { CHECK(0, "%s: forward failed", what); return -1; }
    if (kolmo_pdfd_inverse(o, on, &r, &rn, NULL) != 0) { CHECK(0, "%s: inverse failed", what); free(o); return -1; }
    if (rn != n || memcmp(r, in, n) != 0) { CHECK(0, "%s: round trip differs (%zu vs %zu bytes)", what, rn, n); ok = 0; }
    {   /* the fixed-buffer inverse: exact fit succeeds, one byte short fails */
        uint8_t *f = malloc(n + 1); size_t fn = 0;
        if (f) {
            CHECK(kolmo_pdfd_inverse_into(o, on, f, n, &fn, NULL) == 0 && fn == n && memcmp(f, in, n) == 0, "%s: inverse_into differs", what);
            if (n) CHECK(kolmo_pdfd_inverse_into(o, on, f, n - 1, &fn, NULL) != 0, "%s: inverse_into overran its buffer", what);
            /* the records rebuilt on 2, 6 and 10 threads, with the default batches and one record per batch: the same bytes */
            for (int T = 2; T <= 10; T += 4) for (int pm = 0; pm < 2; pm++) {
                fn = 0; memset(f, 0xA5, n + 1);
                CHECK(kolmo_pdfd_inverse_into_mt(o, on, f, n, &fn, NULL, T, pm ? 1 : 0) == 0 && fn == n && memcmp(f, in, n) == 0 && f[n] == 0xA5, "%s: the inverse on %d threads differs", what, T);
                if (n) CHECK(kolmo_pdfd_inverse_into_mt(o, on, f, n - 1, &fn, NULL, T, pm ? 1 : 0) != 0, "%s: the inverse on %d threads overran its buffer", what, T);
            }
            free(f);
        }
    }
    /* the forward output is a function of the input only: a second run gives the same bytes */
    {
        uint8_t *o2 = NULL; size_t on2 = 0;
        int rc2 = kolmo_pdfd_forward(in, n, &g_opts, &o2, &on2, NULL);
        CHECK(rc2 == 0, "%s: second forward returned %d", what, rc2);   /* an error must not skip the comparison silently */
        if (rc2 == 0) {
            CHECK(on2 == on && memcmp(o2, o, on) == 0, "%s: forward is not deterministic", what);
            free(o2);
        }
    }
    if (st_out) *st_out = st;
    free(o); free(r);
    return ok ? (int)st.rebuilt : -1;
}

static void test_fixture(const char *path) {
    size_t n = 0;
    uint8_t *in = read_file(path, &n);
    kolmo_pdfd_stats st;
    int rebuilt;
    if (!in) { CHECK(0, "cannot read %s", path); return; }
    rebuilt = roundtrip(in, n, "fixture", &st);
    /* the seventh stream (a stored block whose Adler-32 is wrong) does not inflate and stays verbatim */
    CHECK(st.streams == 6, "fixture: %u streams inflated, expected 6", st.streams);
    CHECK(rebuilt == 6, "fixture: %d streams rebuilt, expected 6", rebuilt);
    free(in);
}

static size_t trial_calls;
static size_t trial_half(void *ctx, const uint8_t *u, size_t n) { (void)ctx; (void)u; trial_calls++; return n / 2 + 1; }

/* zlib_strategies.pdf (make_fixtures.py): 20 streams; the empty one (11 bytes) is under every gate */
static void test_strategies(const char *path) {
    size_t n = 0;
    int rc;
    uint8_t *in = read_file(path, &n), *o = NULL;
    size_t on = 0;
    kolmo_pdfd_stats st;
    kolmo_pdfd_opts op;
    if (!in) { CHECK(0, "cannot read %s", path); return; }
    CHECK(roundtrip(in, n, "strategies", &st) == 19, "strategies: %u of %u streams rebuilt, expected 19 of 20", st.rebuilt, st.streams);
    CHECK(st.streams == 20 && st.matched == 19, "strategies: %u streams, %u matched", st.streams, st.matched);
    /* stored: five written as stored blocks, and two that zlib itself stored (noise at level 6, and under Z_FIXED) */
    CHECK(st.matched_kind[0] == 1 && st.matched_kind[1] == 4 && st.matched_kind[2] == 2 && st.matched_kind[3] == 2
          && st.matched_kind[4] == 3 && st.matched_kind[5] == 7,
          "strategies: by kind %u %u %u %u %u %u, expected 1 4 2 2 3 7", st.matched_kind[0], st.matched_kind[1],
          st.matched_kind[2], st.matched_kind[3], st.matched_kind[4], st.matched_kind[5]);
    /* the settings mask: default strategy only (the two all-stored outputs of zlib are also what level 6 and
     * level 1 write for that content) */
    op = g_opts; op.kinds = PDFD_K_DEFAULT;
    rc = kolmo_pdfd_forward(in, n, &op, &o, &on, &st);
    CHECK(rc == 0, "mask: forward returned %d", rc);
    if (rc == 0) { CHECK(st.rebuilt == 3, "mask: %u rebuilt, expected 3", st.rebuilt); free(o); }
    /* the gate: 4 KiB leaves the small streams verbatim */
    op = g_opts; op.min_comp = 0;
    rc = kolmo_pdfd_forward(in, n, &op, &o, &on, &st);
    CHECK(rc == 0, "gate: forward returned %d", rc);
    if (rc == 0) { CHECK(st.rebuilt == 13 && st.matched == 13, "gate: %u rebuilt, expected 13", st.rebuilt); free(o); }
    /* the layout budget: nothing may grow the body past it */
    op = g_opts; op.max_layout = n + 1000;
    rc = kolmo_pdfd_forward(in, n, &op, &o, &on, &st);
    CHECK(rc == 0, "budget: forward returned %d", rc);
    if (rc == 0) {
        CHECK(on <= n + 1000 + 4096 && st.rebuilt >= 1 && st.rebuilt < 19, "budget: %zu bytes from %zu, %u rebuilt", on, n, st.rebuilt);
        free(o);
    }
    /* keep-smaller: a trial that says "half the content" keeps only streams that deflate had made smaller than that */
    op = g_opts; op.trial = trial_half; trial_calls = 0;
    rc = kolmo_pdfd_forward(in, n, &op, &o, &on, &st);
    CHECK(rc == 0, "trial: forward returned %d", rc);
    if (rc == 0) {
        uint8_t *r = NULL; size_t rn = 0;
        CHECK(trial_calls == 19 && st.matched == 19 && st.rebuilt < 19 && st.rebuilt >= 5, "trial: %zu calls, %u rebuilt", trial_calls, st.rebuilt);
        CHECK(kolmo_pdfd_inverse(o, on, &r, &rn, NULL) == 0 && rn == n && memcmp(r, in, n) == 0, "trial: round trip differs");
        free(r); free(o);
    }
    free(in);
}

/* other_encoders.pdf (make_fixtures.py): two streams with flushes in the middle and five Type 1 font programs (binary
 * eexec through zlib and through a flushing writer; hex eexec; indirect lengths; a wrong Length1) */
static void test_other(const char *path) {
    size_t n = 0, on = 0;
    uint8_t *in = read_file(path, &n), *o = NULL;
    kolmo_pdfd_stats st;
    kolmo_pdfd_opts op;
    int rc;
    if (!in) { CHECK(0, "cannot read %s", path); return; }
    CHECK(roundtrip(in, n, "other", &st) == 7, "other: %u of %u streams rebuilt, expected 7 of 7", st.rebuilt, st.streams);
    CHECK(st.streams == 7 && st.matched == 7 && st.reflated == 3 && st.type1 == 2 && st.matched_kind[0] == 4 && st.diff_bytes > 0 && st.diff_bytes < 2000,
          "other: %u streams, %u matched, %u reconstructed (%llu diff bytes), %u fonts, %u zlib", st.streams, st.matched, st.reflated,
          (unsigned long long)st.diff_bytes, st.type1, st.matched_kind[0]);
    /* three LZW streams: early change, /EarlyChange 0, and one without an end code and with bytes after it */
    CHECK(st.lzw_seen == 3 && st.lzw == 3 && st.lzw_out == 30000 + 49000 + 9000 + 4,   /* the last one's trailing bytes read as four more codes */ "other: %u LZW streams of %u, %llu bytes decoded", st.lzw, st.lzw_seen, (unsigned long long)st.lzw_out);
    /* exact zlib settings only: the three flushed streams stay verbatim and no font is decrypted */
    op = g_opts; op.kinds = PDFD_K_ZLIB;
    rc = kolmo_pdfd_forward(in, n, &op, &o, &on, &st);
    CHECK(rc == 0, "other, zlib only: forward returned %d", rc);
    if (rc == 0) {
        CHECK(st.rebuilt == 4 && st.reflated == 0 && st.type1 == 0 && st.lzw == 0, "other, zlib only: %u rebuilt, %u reconstructed, %u fonts, %u LZW", st.rebuilt, st.reflated, st.type1, st.lzw);
        CHECK(kolmo_pdfd_scratch(o, on, NULL, NULL) == PDFD_SCRATCH_BASE, "other, zlib only: scratch %llu", (unsigned long long)kolmo_pdfd_scratch(o, on, NULL, NULL));
        free(o);
    }
    /* the scratch figure names the largest reconstructed content and the largest font */
    rc = kolmo_pdfd_forward(in, n, &g_opts, &o, &on, &st);
    CHECK(rc == 0, "other: forward returned %d", rc);
    if (rc == 0) {
        const uint64_t sc = kolmo_pdfd_scratch(o, on, NULL, NULL);
        CHECK(sc > PDFD_SCRATCH_BASE + PDFD_SCRATCH_REFLATE + 10000 && sc < PDFD_SCRATCH_BASE + PDFD_SCRATCH_REFLATE + PDFD_SCRATCH_LZW + ((uint64_t)2 << 20), "other: scratch %llu", (unsigned long long)sc);
        CHECK(kolmo_pdfd_scratch(o, on > 40 ? 40 : on, NULL, NULL) == 0, "other: a cut recipe has a scratch figure");
        free(o);
    }
    free(in);
}

static void test_random(void) {
    size_t iter;
    for (iter = 0; iter < 200; iter++) {
        size_t n = rnd32() % 6000, i;
        uint8_t *b = malloc(n + 64);
        const char *kw = "stream\r\nendstream\nstream\n";
        if (!b) { CHECK(0, "oom"); return; }
        for (i = 0; i < n; i++) b[i] = (uint8_t)rnd32();
        /* plant keywords and zlib-like headers at random places */
        for (i = 0; i + 24 < n; i += 1 + rnd32() % 400) {
            uint32_t k = rnd32() % 3;
            if (k == 0) memcpy(b + i, kw, 8);
            else if (k == 1) { b[i] = 0x78; b[i + 1] = (uint8_t)(0x9c + (rnd32() % 2) * 0x40); }
            else memcpy(b + i, "stream\n\x78\x9c", 10);
        }
        roundtrip(b, n, "random", NULL);
        free(b);
    }
    roundtrip((const uint8_t *)"", 0, "empty", NULL);
    roundtrip((const uint8_t *)"PDX1", 4, "magic only", NULL);
}

static void test_damage(const char *path, size_t iters) {
    size_t n = 0, on = 0, k;
    uint8_t *in = read_file(path, &n), *o = NULL, *r = NULL;
    if (!in) return;
    if (kolmo_pdfd_forward(in, n, &g_opts, &o, &on, NULL) != 0) { CHECK(0, "damage: forward failed"); free(in); return; }
    for (k = 0; k < iters && on > 0; k++) {
        /* one bit flipped, sometimes the output cut short: the decoder returns 0 or -1, never crashes */
        uint8_t *m = malloc(on);
        size_t at = rnd32() % on, mn = on, rn = 0;
        if (!m) break;
        memcpy(m, o, on);
        m[at] ^= (uint8_t)(1u << (rnd32() % 8));
        if (rnd32() % 4 == 0) mn = at + 1 + rnd32() % (on - at);
        if (kolmo_pdfd_inverse(m, mn, &r, &rn, NULL) == 0) free(r);
        r = NULL;
        free(m);
    }
    /* a few hard cases */
    {
        static const uint8_t bad[][12] = {
            "PDX1", "PDX1\x00", "PDX1\x05\x01\x00", "PDX1\x02\xff\xff\xff\xff\x0f", "PDX1\x03\x01\x00\x00\x03\x09\x09",
            "PDX1\x06\x01\x00\x00\x02\x06\x08\x0f", "PDX1\x05\x01\x00\x00\x01\x0f\x00", "PDX1\x01\x80\x00", "PDX1\x02\x00\x00"};
        size_t i;
        for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
            uint8_t *x = NULL; size_t xn = 0;
            CHECK(kolmo_pdfd_inverse(bad[i], 12, &x, &xn, NULL) != 0, "damage: hard case %zu was accepted", i);
        }
    }
    free(o); free(in);
}

int main(int argc, char **argv) {
    const char *fixture = argc > 1 ? argv[1] : "tests/pdfflate/zlib_settings.pdf";
    const char *fixture2 = argc > 2 ? argv[2] : "tests/pdfflate/zlib_strategies.pdf";
    const char *fixture3 = argc > 3 ? argv[3] : "tests/pdfflate/other_encoders.pdf";
    test_fixture(fixture);
    test_strategies(fixture2);
    test_other(fixture3);
    test_damage(fixture3, 2000);
    test_damage(fixture2, 150);
    test_random();
    test_damage(fixture, 3000);
    if (fails) { fprintf(stderr, "test-pdfflate: %d failure(s)\n", fails); return 1; }
    printf("test-pdfflate: ok\n");
    return 0;
}
