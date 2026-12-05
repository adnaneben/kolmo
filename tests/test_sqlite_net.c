/* The SQLite route keeps the smaller (core/compress.c, sql_compress_frame): at ultra, a database is coded on the normal
 * path first and the route's frame is kept only when it is smaller, so it never comes out larger than on the normal
 * path, even when the route is taken against the probe's advice.
 *   usage: test-sqlite-net DB...   (the fuzz seeds fuzz/corpus/sqlite/{p512,blobs}.db: one selector byte, then a database;
 *                                   tests/sqlite/adv-*.db: content the normal path codes in 1-10% of its size)
 * Each database is also rewritten with every page after the first replaced by random bytes (a valid header over
 * high-entropy pages, which the route codes no better than the normal path). For each input: the normal path's frame
 * (compress_core), then the frame with the route forced (sql_force_route = 1, the probe skipped) and with the probe;
 * neither may be larger than the normal frame, and both must decode back. Forced, the route must have been tried, and
 * on the random pages (the adversarial case) the frame kept must be the normal path's.
 * Then the graph-leaf rule (formats/LANE_RULES.md, after the #130 review): a graph block (codec 12) takes its leaves'
 * codec ids from the payload with no allow-list, so codec 53 has no function in the codec table and only decode.c
 * decodes it (sql_decode_frame, the whole frame). A graph frame whose leaf names 53 must fail cleanly, in every mode;
 * the same frame with a stored leaf (codec 0) decodes, so the frame itself is sound and only the leaf's codec fails. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/kolmo.c"

static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint8_t rnd8(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint8_t)(rng >> 24); }

static int one(const char *name, const uint8_t *s, size_t n, int random_pages) {
    kolmo_params p = {0}; kolmo_params_for_level(KOLMO_LEVEL_ULTRA, &p); p.threads = 1;
    size_t cap = kolmo_bound(n, &p); uint8_t *a = malloc(cap), *b = malloc(cap), *o = malloc(n); int bad = 0;
    if (!a || !b || !o) { fprintf(stderr, "alloc\n"); exit(2); }
    int64_t zn = compress_core(s, -1, n, a, -1, cap, &p);
    for (int force = 0; force < 2; force++) {
        sql_force_route = force; int net0 = sql_net_runs;
        int64_t z = kolmo_compress(s, n, b, cap, &p);
        int ok = z > 0 && zn > 0 && z <= zn && kolmo_decompress(b, (size_t)z, o, n, 1) == (int64_t)n && !memcmp(o, s, n);
        int routed = z > 0 && b[HDR + 12] == C_SQL;
        printf("  %-14s %s: normal %lld, frame %lld (%s%s)%s\n", name, force ? "forced" : "probe ", (long long)zn, (long long)z,
               routed ? "route" : "normal path", sql_net_runs > net0 ? ", route tried" : "", ok ? "" : "  FAIL");
        if (force && sql_net_runs == net0) { printf("  the route was not tried when forced  FAIL\n"); bad++; }
        /* the adversarial case: on high-entropy pages the route loses, and the normal path's frame must be the one kept */
        if (force && random_pages && (routed || z != zn)) { printf("  the normal path's frame was not kept on high-entropy pages  FAIL\n"); bad++; }
        bad += !ok;
    }
    sql_force_route = 0;
    free(a); free(b); free(o);
    return bad;
}

static size_t put_uv(uint8_t *p, uint64_t v) { size_t i = 0; while (v >= 0x80) { p[i++] = (uint8_t)(v | 0x80); v >>= 7; } p[i++] = (uint8_t)v; return i; }
/* a one-block frame: a graph program with no nodes and one leaf (stream 0) of codec cc holding leaf[0..ln), n raw bytes */
static size_t graph_leaf_frame(uint8_t *f, int mode, int cc, const uint8_t *raw, size_t n, const uint8_t *leaf, size_t ln) {
    uint8_t *e = f + HDR, *pay = f + HDR + IDX; size_t j = 0;
    pay[j++] = T_KG; pay[j++] = 0; pay[j++] = 0; pay[j++] = 0;            /* plan: graph, tflag 0 */
    pay[j++] = 'G'; pay[j++] = 1; j += put_uv(pay + j, 0); j += put_uv(pay + j, 1);   /* no nodes, one leaf */
    j += put_uv(pay + j, 0); pay[j++] = (uint8_t)cc; j += put_uv(pay + j, n); j += put_uv(pay + j, ln);
    memcpy(pay + j, leaf, ln); j += ln;
    memset(f, 0, HDR + IDX); memcpy(f, "CZN1", 4); f[4] = KOLMO_MAX_VERSION; f[5] = (uint8_t)mode;
    put64(f + 12, n); put32(f + 20, 1); put32(f + 24, (uint32_t)n);
    put32(e, (uint32_t)n); put32(e + 4, (uint32_t)j); put32(e + 8, blk_sum(raw, n)); e[12] = C_GRAPH;
    uint32_t hc = kolmo_crc32c(0, f, 28); hc = kolmo_crc32c(hc, e, IDX); put32(f + 28, hc);
    return HDR + IDX + j;
}
static int graph_leaf_53(const uint8_t *s, size_t n) {
    int bad = 0; const kolmo_codec *c = codec_get(C_SQL);
    if (!c || c->compress || c->decompress || c->bound) { printf("  codec 53 has a function in the codec table  FAIL\n"); bad++; }
    /* the leaf data: the database itself (as a stored leaf would hold it), then a real codec-53 block (the nested frame) */
    kolmo_params p = {0}; kolmo_params_for_level(KOLMO_LEVEL_ULTRA, &p); p.threads = 1;
    size_t cap = kolmo_bound(n, &p); uint8_t *z = malloc(cap), *f = malloc(cap + n + 64), *o = malloc(n);
    if (!z || !f || !o) { fprintf(stderr, "alloc\n"); exit(2); }
    sql_force_route = 1; int64_t zn = kolmo_compress(s, n, z, cap, &p); sql_force_route = 0;
    int routed = zn > 0 && z[HDR + 12] == C_SQL;
    const uint8_t *body = routed ? z + HDR + IDX + 4 : s; size_t bn = routed ? (size_t)zn - HDR - IDX - 4 : n;
    static const int modes[] = {KOLMO_RT, KOLMO_FAST, KOLMO_MAX, KOLMO_ULTRA};
    for (size_t m = 0; m < sizeof modes / sizeof modes[0]; m++) {
        size_t fn = graph_leaf_frame(f, modes[m], C_STORE, s, n, s, n);
        int64_t r = kolmo_decompress(f, fn, o, n, 1);
        int ok = r == (int64_t)n && !memcmp(o, s, n);
        printf("  graph frame, mode %d, stored leaf: %lld%s\n", modes[m], (long long)r, ok ? " (decodes)" : "  FAIL");
        bad += !ok;
        for (int k = 0; k < 2; k++) {
            const uint8_t *lf = k ? body : s; size_t ln = k ? bn : n;
            fn = graph_leaf_frame(f, modes[m], C_SQL, s, n, lf, ln);
            for (int t = 1; t <= 4; t += 3) {
                memset(o, 0, n); r = kolmo_decompress(f, fn, o, n, t);
                int clean = r == KOLMO_ERR_CORRUPT;
                printf("  graph frame, mode %d, leaf naming 53 (%s), T%d: %lld%s\n", modes[m], k ? (routed ? "codec-53 block" : "database") : "database",
                       t, (long long)r, clean ? " (refused)" : "  FAIL");
                bad += !clean;
            }
        }
    }
    free(z); free(f); free(o);
    return bad;
}

int main(int argc, char **argv) {
    int bad = 0;
    for (int i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb"); if (!f) { perror(argv[i]); return 2; }
        fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *d = malloc((size_t)l); if (!d || fread(d, 1, (size_t)l, f) != (size_t)l) return 2; fclose(f);
        int seed = l > 16 && memcmp(d, "SQLite format 3", 16) != 0;          /* a fuzz seed starts with its selector byte */
        const uint8_t *s = d + seed; size_t n = (size_t)l - (size_t)seed;
        uint32_t P = (uint32_t)s[16] << 8 | s[17]; if (P == 1) P = 65536;
        bad += one(argv[i], s, n, 0);
        uint8_t *r = malloc(n); memcpy(r, s, n);
        for (size_t k = P; k < n; k++) r[k] = rnd8();                       /* high-entropy pages, valid header */
        char nm[300]; snprintf(nm, sizeof nm, "%s+random", argv[i]);
        bad += one(nm, r, n, 1);
        if (i == 1) bad += graph_leaf_53(s, n);
        free(r); free(d);
    }
    printf("test_sqlite_net: %s\n", bad ? "FAIL" : "OK (never larger than the normal path; a graph leaf naming 53 is refused)");
    return bad != 0;
}
