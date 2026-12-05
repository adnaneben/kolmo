/* The SQLite route's safety net (core/compress.c, sql_compress_frame): at ultra, a database never comes out larger than
 * on the normal path, even when the route is taken against the probe's advice.
 *   usage: test-sqlite-net DB...   (the fuzz seeds fuzz/corpus/sqlite/{p512,blobs}.db: one selector byte, then a database)
 * Each database is also rewritten with every page after the first replaced by random bytes (a valid header over
 * high-entropy pages, which the route codes no better than the normal path). For each input: the normal path's frame
 * (compress_core), then the frame with the route forced (sql_force_route = 1, the probe skipped) and with the probe;
 * neither may be larger than the normal frame, and both must decode back. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/kolmo.c"

static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint8_t rnd8(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint8_t)(rng >> 24); }

static int one(const char *name, const uint8_t *s, size_t n, int random_pages) {
    kolmo_params p; kolmo_params_for_level(KOLMO_LEVEL_ULTRA, &p); p.threads = 1;
    size_t cap = kolmo_bound(n, &p); uint8_t *a = malloc(cap), *b = malloc(cap), *o = malloc(n); int bad = 0;
    if (!a || !b || !o) { fprintf(stderr, "alloc\n"); exit(2); }
    int64_t zn = compress_core(s, -1, n, a, -1, cap, &p);
    for (int force = 0; force < 2; force++) {
        sql_force_route = force; int net0 = sql_net_runs;
        int64_t z = kolmo_compress(s, n, b, cap, &p);
        int ok = z > 0 && zn > 0 && z <= zn && kolmo_decompress(b, (size_t)z, o, n, 1) == (int64_t)n && !memcmp(o, s, n);
        int routed = z > 0 && b[HDR + 12] == C_SQL;
        printf("  %-14s %s: normal %lld, frame %lld (%s%s)%s\n", name, force ? "forced" : "probe ", (long long)zn, (long long)z,
               routed ? "route" : "normal path", sql_net_runs > net0 ? ", safety net ran" : "", ok ? "" : "  FAIL");
        if (force && random_pages && sql_net_runs == net0 && routed) { printf("  the net did not run on high-entropy pages  FAIL\n"); bad++; }
        bad += !ok;
    }
    sql_force_route = 0;
    free(a); free(b); free(o);
    return bad;
}

int main(int argc, char **argv) {
    int bad = 0;
    for (int i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb"); if (!f) { perror(argv[i]); return 2; }
        fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *d = malloc((size_t)l); if (!d || fread(d, 1, (size_t)l, f) != (size_t)l) return 2; fclose(f);
        const uint8_t *s = d + 1; size_t n = (size_t)l - 1;                 /* the selector byte of the fuzz seed */
        uint32_t P = (uint32_t)s[16] << 8 | s[17]; if (P == 1) P = 65536;
        bad += one(argv[i], s, n, 0);
        uint8_t *r = malloc(n); memcpy(r, s, n);
        for (size_t k = P; k < n; k++) r[k] = rnd8();                       /* high-entropy pages, valid header */
        char nm[300]; snprintf(nm, sizeof nm, "%s+random", argv[i]);
        bad += one(nm, r, n, 1);
        free(r); free(d);
    }
    printf("test_sqlite_net: %s\n", bad ? "FAIL" : "OK (never larger than the normal path)");
    return bad != 0;
}
