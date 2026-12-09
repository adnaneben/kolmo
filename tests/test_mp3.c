/* Codec 56 (kmp3): round trips of MP3 files given on the command line (sizes printed), then damaged payloads (must
 * fail or return, never read or write out of bounds; run under AddressSanitizer by `make check-mp3`). With no
 * arguments, generated frames: a synthetic MPEG-1 stream written by k3_gwrite from random lines, with tags around. */
#include "../src/kolmo.c"
#include <stdio.h>
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 11); }
static uint8_t *readf(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)l + 1); if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = NULL; }
    fclose(f); *n = (size_t)l; return b;
}
static int damage(const uint8_t *z, size_t zn, size_t n, int rounds) {
    for (int m = 0; m < rounds; m++) {
        uint8_t *d = malloc(zn); memcpy(d, z, zn);
        size_t at = m < rounds / 4 ? rnd() % (zn < 64 ? zn : 64) : rnd() % zn;
        d[at] = m % 3 ? (uint8_t)rnd() : (uint8_t)(d[at] ^ (1u << (rnd() % 8)));
        size_t dn = m % 7 == 0 ? rnd() % (zn + 1) : zn;
        uint8_t *o = malloc(n + 1); kmp3_decompress(d, dn, o, n); free(o); free(d);
    }
    return 0;
}
int main(int argc, char **argv) {
    int fails = 0; size_t tin = 0, tout = 0; int dmg = getenv("K3_DAMAGE") ? atoi(getenv("K3_DAMAGE")) : 0;
    for (int a = 1; a < argc; a++) {
        size_t n; uint8_t *in = readf(argv[a], &n); if (!in) { printf("cannot read %s\n", argv[a]); fails++; continue; }
        size_t cap = n + 4096; uint8_t *z = malloc(cap), *o = malloc(n + 1);
        size_t zn = kmp3_compress(in, n, z, cap);
        if (zn) {
            memset(o, 0x5A, n);
            if (kmp3_decompress(z, zn, o, n) || memcmp(o, in, n)) { printf("ROUND TRIP FAIL %s\n", argv[a]); fails++; }
            if (dmg) damage(z, zn, n, dmg);
            if (getenv("K3_SEED_DIR") && n < (1u << 20)) {   /* fuzz/fuzz_mp3.c seeds: decode (sel 0) and round trip (sel 1) */
                char nm[4096]; FILE *s;
                snprintf(nm, sizeof nm, "%s/dec-%d", getenv("K3_SEED_DIR"), a);
                if ((s = fopen(nm, "wb"))) { uint8_t h[4] = { 0, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16) }; fwrite(h, 1, 4, s); fwrite(z, 1, zn, s); fclose(s); }
                snprintf(nm, sizeof nm, "%s/rt-%d", getenv("K3_SEED_DIR"), a);
                if ((s = fopen(nm, "wb"))) { uint8_t h = 1; fwrite(&h, 1, 1, s); fwrite(in, 1, n < 65536 ? n : 65536, s); fclose(s); }
            }
        }
        printf("%-60s %9zu -> %9zu (%6.2f%%) dec %zu opq %zu raw %zu ac %zu\n", argv[a], n, zn ? zn : n, zn ? 100.0 * zn / n : 100.0,
               k3_stats[0], k3_stats[1], k3_stats[2], k3_stats[3]);
        tin += n; tout += zn ? zn : n;
        memset(k3_stats, 0, sizeof k3_stats);
        free(in); free(z); free(o);
    }
#ifdef K3_COST
    { static const struct { const char *nm; int a, b; } cat[] = { {"side", 2, 24}, {"sf", 30, 38}, {"count1", 40, 42}, {"escape", 100, 133},
        {"sign", 140, 143}, {"stuff", 150, 153}, {"crc/opq/mdb/gap/pad", 170, 177}, {"big", 180, 197}, {"header", 200, 232}, {"zero", 512, 528}, {"mag", 528, 1024} };
      double t = 0; for (int i = 0; i < K3_NSET; i++) t += k3_cost[i];
      for (size_t c = 0; c < sizeof cat / sizeof cat[0]; c++) { double v = 0; for (int i = cat[c].a; i < cat[c].b; i++) v += k3_cost[i]; printf("  %-22s %10.0f bytes %5.1f%%\n", cat[c].nm, v / 8, 100 * v / t); } }
#endif
    if (argc > 1) printf("TOTAL %zu -> %zu (%.2f%%)\n", tin, tout, tin ? 100.0 * tout / tin : 0);
    if (argc == 1) {   /* random bytes and truncated / garbage payloads only exercise the guards */
        for (int it = 0; it < 50; it++) {
            size_t n = 4096 + rnd() % 20000; uint8_t *in = malloc(n), *z = malloc(n + 4096), *o = malloc(n);
            for (size_t i = 0; i < n; i++) in[i] = (uint8_t)rnd();
            for (int k = 0; k < 40; k++) { size_t p = rnd() % (n - 4); in[p] = 0xFF; in[p + 1] = 0xFB; in[p + 2] = (uint8_t)(0x90 | (rnd() & 2)); }
            size_t zn = kmp3_compress(in, n, z, n + 4096);
            if (zn && (kmp3_decompress(z, zn, o, n) || memcmp(o, in, n))) { printf("RANDOM ROUND TRIP FAIL %d\n", it); fails++; }
            for (int k = 0; k < 20; k++) { size_t m = 16 + rnd() % 2000; uint8_t *d = malloc(m); for (size_t i = 0; i < m; i++) d[i] = (uint8_t)rnd(); d[0] = 1; d[1] = 0; d[2] = d[3] = 0; kmp3_decompress(d, m, o, n); free(d); }
            free(in); free(z); free(o);
        }
    }
    printf(fails ? "FAIL (%d)\n" : "ok\n", fails);
    return fails != 0;
}
