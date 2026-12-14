/* Standalone synthetic experiment. Link against an unmodified main archive.
 * For the probe only, rename just the entry point in main's pdfflate.c. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include "kolmo.h"
#include "algo/pdfflate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "failed line %d %s\n", __LINE__, #x); exit(1); } } while (0)
#define LIMIT (UINT64_C(512) << 20)
static const char *name;

#ifdef PROBE
int stock_forward(const uint8_t *, size_t, const kolmo_pdfd_opts *, uint8_t **, size_t *, kolmo_pdfd_stats *);
static int retry, calls, retries;
static size_t ceiling(size_t n, const kolmo_pdfd_opts *o) {
    return o->max_layout ? o->max_layout : PDFD_LAYOUT_FACTOR * n + PDFD_LAYOUT_SLACK;
}
static size_t unknown(void *ctx, const uint8_t *s, size_t n) {
    (void)ctx; (void)s; (void)n;
    return 0;
}
int kolmo_pdfd_forward(const uint8_t *s, size_t n, const kolmo_pdfd_opts *o,
                       uint8_t **out, size_t *len, kolmo_pdfd_stats *st) {
    calls++;
    int rc = stock_forward(s, n, o, out, len, st);
    if (rc || !retry || !o || !st || o->trial || o->min_comp != 1024 ||
        ceiling(n, o) <= n || st->jpeg_seen || st->lzw_seen || st->fonts ||
        st->type1 || st->reflated) return rc;
    size_t budget = ceiling(n, o) - n;
    /* One retry only after first fit would miss the done-share gate. */
    if (st->rebuilt != 1 || st->streams < 2 || st->deflate_bytes * 8 >= n ||
        st->inflated_bytes <= budget / 2) return 0;
    kolmo_pdfd_kinds c;
    kolmo_pdfd_census(s, n, o->min_comp, NULL, &c);
    if (!c.flate || c.streams != st->streams || c.dct_gated || c.dct_other || c.lzw) return 0;
    kolmo_pdfd_opts p = *o;
    p.trial_min = budget / 2 + 1;
    p.trial = unknown;
    free(*out);
    *out = NULL;
    *len = 0;
    retries++;
    return stock_forward(s, n, &p, out, len, st);
}
static void layout(const uint8_t *s, size_t n, size_t limit) {
    kolmo_pdfd_opts o = {.min_comp = 1024, .max_layout = limit};
    kolmo_pdfd_stats st;
    size_t len, m;
    uint8_t *pd, *back;
    calls = retries = 0;
    CHECK(ceiling(n, &o) >= n);
    CHECK(!kolmo_pdfd_forward(s, n, &o, &pd, &len, &st));
    CHECK(!kolmo_pdfd_inverse(pd, len, &back, &m, NULL) && m == n && !memcmp(s, back, n));
    CHECK(!st.reflated && !st.diff_bytes && calls == 1);
    size_t body = n + st.inflated_bytes - st.deflate_bytes;
    CHECK(body <= ceiling(n, &o) && len > body);
    printf("layout %s %s %zu %zu %u %u %u %llu %llu %zu %zu %d\n",
           name, retry ? "reserve" : "first", n, ceiling(n, &o), st.streams, st.matched,
           st.rebuilt, (unsigned long long)st.deflate_bytes, (unsigned long long)st.inflated_bytes,
           body, len, retries);
    free(pd);
    free(back);
}
#endif

static void frame(const uint8_t *s, size_t n, const char *mode) {
    kolmo_params q = {.threads = 1, .mem_limit = LIMIT};
    CHECK(!kolmo_params_for_level(KOLMO_LEVEL_ULTRA, &q));
    if (strcmp(mode, "plain")) q.transforms |= KOLMO_T_REBUILD;
    size_t cap = kolmo_bound(n, &q);
    uint8_t *z = malloc(cap), *back = malloc(n);
    CHECK(z && back);
    int attempts = 0;
#ifdef PROBE
    calls = retries = 0;
    retry = !strcmp(mode, "reserve");
#endif
    int64_t l = kolmo_compress(s, n, z, cap, &q);
    CHECK(l >= 52);
#ifdef PROBE
    CHECK(calls == 1);
    attempts = retries;
#endif
    kolmo_decode_limits d = {.max_memory = LIMIT, .max_output_bytes = n};
    CHECK(kolmo_decompress_limited(z, (size_t)l, back, n, 1, &d) == (int64_t)n && !memcmp(s, back, n));
    char path[128];
    CHECK(snprintf(path, sizeof path, "%s.%s.klm", name, mode) < (int)sizeof path);
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(z, 1, l, f) == (size_t)l && !fclose(f));
    printf("frame %s %s %zu %zu %s %d\n", name, mode, n, (size_t)l,
           z[44] == 20 && z[45] == 15 && z[48] == 12 ? "pdf" : "ordinary", attempts);
    free(z);
    free(back);
}
int main(int argc, char **argv) {
#ifdef __APPLE__
    CHECK(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0) && qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    CHECK(argc == 3);
    name = argv[1];
    FILE *f = fopen(name, "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    long n = ftell(f);
    CHECK(n > 0 && n < (1 << 20));
    rewind(f);
    uint8_t *s = malloc(n);
    CHECK(s && fread(s, 1, n, f) == (size_t)n && !fclose(f));
#ifdef PROBE
    if (strcmp(argv[2], "frames")) {
        for (retry = 0; retry <= 1; retry++) layout(s, n, strtoul(argv[2], NULL, 10));
    } else {
        frame(s, n, "first");
        frame(s, n, "reserve");
    }
#else
    if (!strcmp(argv[2], "verify")) {
        char path[128];
        CHECK(snprintf(path, sizeof path, "%s.reserve.klm", name) < (int)sizeof path);
        FILE *input = fopen(path, "rb");
        uint8_t *z = malloc(n + 1), *back = malloc(n);
        CHECK(input && z && back);
        size_t l = fread(z, 1, n + 1, input);
        CHECK(l && l <= (size_t)n && feof(input) && !ferror(input) && !fclose(input));
        kolmo_decode_limits d = {.max_memory = LIMIT, .max_output_bytes = n};
        CHECK(kolmo_decompress_limited(z, l, back, n, 1, &d) == n && !memcmp(s, back, n));
        printf("stock-decode %s reserve exact\n", name);
        free(z);
        free(back);
        free(s);
        return 0;
    }
    CHECK(!strcmp(argv[2], "frames"));
    frame(s, n, "plain");
    frame(s, n, "stock");
#endif
    free(s);
    return 0;
}
