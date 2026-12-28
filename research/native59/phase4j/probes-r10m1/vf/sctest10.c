/* SPDX-License-Identifier: Apache-2.0
 *
 * sctest10.c: verify:R10-frames' own test of lane SC's shared CRC pass (CLAUDE 2026-12-28 (verify:R10-frames), new
 * file, test only; written without reading probes-sc/sc_crc_test.c's body). Linked with one tree's frame.c, sort.c,
 * inverse.c and model/pjm.c (the round-10 tree; the base has no b4_pack_crc()). The oracle is a bitwise CRC-32C
 * (Castagnoli polynomial 0x1EDC6F41, reflected 0x82F63B78; Castagnoli, Braeuer and Herrmann, "Optimization of cyclic
 * redundancy-check codes with 24 and 32 parity bits", IEEE Trans. Commun. 41(6), 1993), checked at start against the
 * standard check value crc32c("123456789") = 0xE3069283, and continued from a previous value p as ~crc(~p, bytes).
 *
 * Modes:
 *   api SEED     every size class around the frame's CRC boundaries (0..9, 4095/4096/4097, SC_MIN = P4J_CRC_MIN = 65536
 *                +-1 / +7 / +8, 131072 +-1, CRC_PAR = 2^20 +-1, 3 MiB + 5, random sizes), contents random / text-like
 *                / zeros / runs / half and half, every policy 0-12, threads 1 2 3 4 8 16 (big sizes) and random
 *                previous CRC values. Per case:
 *                  (1) b4_pack_crc() returns b4_pack()'s length and frame byte for byte; on success *crc = oracle(prev,
 *                      src); on refusal (z = 0) *crc unchanged;
 *                  (2) cap too small by one byte and cap = 0: b4_pack_crc() and b4_pack() give the same length (and
 *                      frame when written), *crc follows rule (1);
 *                  (3) b4_unpack_crc() with and without a release callback: rc 0, output exact, *crc = oracle(prev2,
 *                      out), release called as often as by b4_unpack_ex() (at most once);
 *                  (4) budget 0 and the frame's CRC word, the container-relevant header bytes and a payload byte
 *                      damaged: b4_unpack_crc()'s verdict equals b4_unpack_ex()'s; on refusal *crc unchanged; on
 *                      acceptance (none expected with the CRC on) the output equals b4_unpack_ex()'s.
 *   conc SEED    8 OS threads at once, each running 40 api-style cases (b4_pack_crc / b4_pack / b4_unpack_crc /
 *                b4_unpack_ex mixed, codec threads 1-4, sizes 64 KiB - 3 MiB): the per-thread pointers sc_enc / sc_dec
 *                must not mix callers (every value checked against the oracle).
 *   fuzz FILE POLICY THREADS N SEED   N damaged copies (bit flips anywhere, payload flips, truncations) of FILE's frame:
 *                b4_unpack_crc() and b4_unpack_ex() (both with a release callback on half of the cases) must agree on
 *                the verdict and the output; *crc unchanged on refusal. Line per kind: counts.
 * Prints FAIL lines and "SCTEST10 PASS <mode> cases=N"; exit 1 on any failure.
 */
#include "frame.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t T[256];
static void tinit(void) {
    for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0x82f63b78u & (0u - (c & 1))); T[i] = c; }
}
static uint32_t oracle(uint32_t prev, const uint8_t *p, size_t n) {
    uint32_t c = ~prev;
    for (size_t i = 0; i < n; i++) c = T[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}
static uint64_t rng(uint64_t *s) { uint64_t z = (*s += 0x9e3779b97f4a7c15ull); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull; z = (z ^ (z >> 27)) * 0x94d049bb133111ebull; return z ^ (z >> 31); }
static uint64_t fnv(const uint8_t *p, size_t n) { uint64_t h = 1469598103934665603ull; for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; } return h; }

static long fails;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
#define FAIL(...) do { pthread_mutex_lock(&mu); fails++; if (fails < 60) { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } pthread_mutex_unlock(&mu); } while (0)

static void fill(uint8_t *x, size_t n, int kind, uint64_t *s) {
    static const char *w[] = {"the ", "of ", "and ", "frame ", "block ", "column ", "segment ", "\n", "CRC ", "0123 "};
    size_t i = 0;
    switch (kind) {
    case 0: for (; i < n; i++) x[i] = (uint8_t)rng(s); break;
    case 1: while (i < n) { const char *t = w[rng(s) % 10]; for (; *t && i < n; t++) x[i++] = (uint8_t)*t; } break;
    case 2: memset(x, 0, n); break;
    case 3: while (i < n) { uint8_t b = (uint8_t)(rng(s) % 4); size_t r = 1 + rng(s) % 3000; for (; r && i < n; r--) x[i++] = b; } break;
    default: fill(x, n / 2, 1, s); fill(x + n / 2, n - n / 2, 0, s); break;
    }
}
static int rel_count;
static __thread int rel_local;
static void rel(void *ctx) { (void)ctx; rel_local++; }

/* one api case; returns the number of checks made */
static long one(const uint8_t *x, size_t n, int policy, int th, uint64_t *s, int quick) {
    long checks = 0;
    size_t cap = b4_bound(n) ? b4_bound(n) : 64;
    uint8_t *f1 = malloc(cap), *f2 = malloc(cap), *o1 = malloc(n ? n : 1), *o2 = malloc(n ? n : 1);
    uint32_t prev = (rng(s) & 3) ? (uint32_t)rng(s) : 0, c = prev;
    size_t z1 = b4_pack(x, n, f1, cap, policy, th);
    size_t z2 = b4_pack_crc(x, n, f2, cap, policy, th, &c);
    checks++;
    if (z1 != z2 || (z1 && memcmp(f1, f2, z1))) FAIL("frame n=%zu p=%d t=%d z %zu/%zu", n, policy, th, z1, z2);
    if (z2 ? c != oracle(prev, x, n) : c != prev) FAIL("enc crc n=%zu p=%d t=%d z=%zu", n, policy, th, z2);
    if (!z1) goto out;
    if (!quick) { /* (2) caps that refuse */
        size_t caps[2] = {z1 - 1, 0};
        for (int k = 0; k < 2; k++) {
            uint32_t d = prev;
            size_t a = b4_pack(x, n, f2, caps[k], policy, th);
            uint8_t *g = malloc(cap);
            size_t b = b4_pack_crc(x, n, g, caps[k], policy, th, &d);
            checks++;
            if (a != b) FAIL("cap %zu n=%zu p=%d t=%d z %zu/%zu", caps[k], n, policy, th, a, b);
            if (b ? d != oracle(prev, x, n) : d != prev) FAIL("cap crc %zu n=%zu p=%d", caps[k], n, policy);
            free(g);
        }
        memcpy(f2, f1, z1);
    }
    for (int r = 0; r < 2; r++) { /* (3) decode, release or not */
        uint32_t p2 = (uint32_t)rng(s), d = p2;
        int n1, n2;
        rel_local = 0; int e1 = b4_unpack_ex(f1, z1, o1, n, th, SIZE_MAX, r ? rel : NULL, NULL); n1 = rel_local;
        rel_local = 0; int e2 = b4_unpack_crc(f1, z1, o2, n, th, SIZE_MAX, r ? rel : NULL, NULL, &d); n2 = rel_local;
        checks++;
        if (e1 || e2 || memcmp(o1, x, n) || memcmp(o2, x, n)) FAIL("dec n=%zu p=%d t=%d r=%d rc %d/%d", n, policy, th, r, e1, e2);
        if (d != oracle(p2, x, n)) FAIL("dec crc n=%zu p=%d t=%d r=%d", n, policy, th, r);
        if (n1 != n2 || n1 > 1) FAIL("release count n=%zu p=%d t=%d %d/%d", n, policy, th, n1, n2);
    }
    if (!quick) { /* (4) refusals: budget 0, damaged CRC word, header byte, payload byte */
        for (int k = 0; k < 4; k++) {
            memcpy(f2, f1, z1);
            size_t budget = SIZE_MAX;
            if (k == 0) budget = 0;
            else if (k == 1) f2[12 + rng(s) % 4] ^= (uint8_t)(1u << (rng(s) % 8));
            else if (k == 2) f2[rng(s) % (z1 < 16 ? z1 : 16)] ^= (uint8_t)(1u << (rng(s) % 8));
            else f2[z1 > 17 ? 16 + rng(s) % (z1 - 16) : z1 - 1] ^= (uint8_t)(1u << (rng(s) % 8));
            uint32_t p2 = (uint32_t)rng(s), d = p2;
            memset(o1, 0xa5, n ? n : 1); memset(o2, 0xa5, n ? n : 1);
            int e1 = b4_unpack_ex(f2, z1, o1, n, th, budget, NULL, NULL);
            int e2 = b4_unpack_crc(f2, z1, o2, n, th, budget, NULL, NULL, &d);
            checks++;
            if (e1 != e2) FAIL("damage verdict k=%d n=%zu p=%d t=%d %d/%d", k, n, policy, th, e1, e2);
            if (e2 && d != p2) FAIL("damage crc changed k=%d n=%zu p=%d t=%d", k, n, policy, th);
            if (!e2 && (memcmp(o1, o2, n) || d != oracle(p2, o2, n))) FAIL("damage accepted differently k=%d n=%zu", k, n);
        }
    }
out:
    free(f1); free(f2); free(o1); free(o2);
    return checks;
}

static long api(uint64_t seed) {
    size_t S[] = {0, 1, 2, 3, 7, 8, 9, 63, 64, 4095, 4096, 4097, 65535, 65536, 65537, 65543, 65544, 98304, 131071, 131072,
                  131073, 1048575, 1048576, 1048577, 3145733};
    int TH[] = {1, 2, 3, 4, 8, 16};
    uint64_t s = seed; long checks = 0, cases = 0;
    size_t maxn = 3145733 + 8;
    uint8_t *x = malloc(maxn);
    for (size_t i = 0; i < sizeof S / sizeof *S; i++) {
        size_t n = S[i];
        for (int pol = 0; pol <= 12; pol++) {
            fill(x, n, (int)((i + pol) % 5), &s);
            if (n >= 1048575) { for (int t = 0; t < 6; t++) { checks += one(x, n, pol, TH[t], &s, t > 1); cases++; } }
            else { checks += one(x, n, pol, TH[(i + pol) % 6], &s, 0); cases++; }
        }
    }
    for (int k = 0; k < 120; k++) { /* random sizes, random policy and threads */
        size_t n = (k & 1) ? 1 + rng(&s) % (1u << 20) : 65536 - 300 + rng(&s) % 600;
        int pol = (int)(rng(&s) % 13), t = TH[rng(&s) % 6];
        fill(x, n, (int)(rng(&s) % 5), &s);
        checks += one(x, n, pol, t, &s, 0); cases++;
    }
    free(x);
    printf("api cases %ld checks %ld\n", cases, checks);
    return cases;
}

typedef struct { uint64_t seed; long cases; } CA;
static void *conc_main(void *arg) {
    CA *a = arg; uint64_t s = a->seed;
    uint8_t *x = malloc(3 << 20);
    for (int k = 0; k < 40; k++) {
        size_t n = 65536 + rng(&s) % (3u << 20) - 1;
        if (n > (3u << 20)) n = 3u << 20;
        int pol = 7 + (int)(rng(&s) % 6), t = 1 + (int)(rng(&s) % 4);
        if (rng(&s) % 3 == 0) pol = (int)(rng(&s) % 7);
        fill(x, n, (int)(rng(&s) % 5), &s);
        one(x, n, pol, t, &s, 1); a->cases++;
    }
    free(x);
    return NULL;
}
static long conc(uint64_t seed) {
    pthread_t th[8]; CA a[8]; long cases = 0;
    for (int i = 0; i < 8; i++) { a[i].seed = seed * 131 + (uint64_t)i; a[i].cases = 0; pthread_create(th + i, NULL, conc_main, a + i); }
    for (int i = 0; i < 8; i++) { pthread_join(th[i], NULL); cases += a[i].cases; }
    printf("conc cases %ld (8 OS threads)\n", cases);
    return cases;
}

static long fuzz(const char *file, int policy, int th, long nmut, uint64_t seed) {
    FILE *f = fopen(file, "rb"); if (!f) { FAIL("open %s", file); return 0; }
    fseek(f, 0, SEEK_END); size_t n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *x = malloc(n ? n : 1); if (fread(x, 1, n, f) != n) { FAIL("read"); return 0; } fclose(f);
    size_t cap = b4_bound(n); uint8_t *fr = malloc(cap), *g = malloc(cap), *o1 = malloc(n ? n : 1), *o2 = malloc(n ? n : 1);
    size_t z = b4_pack(x, n, fr, cap, policy, 1);
    if (!z) { FAIL("no frame %s p=%d", file, policy); return 0; }
    uint64_t s = seed; long kinds[3][3] = {{0}};
    for (long i = 0; i < nmut; i++) {
        int kind = (int)(rng(&s) % 3); size_t zz = z;
        memcpy(g, fr, z);
        if (kind == 0) { int k = 1 + (int)(rng(&s) % 2); while (k--) g[rng(&s) % z] ^= (uint8_t)(1u << (rng(&s) % 8)); }
        else if (kind == 1) { size_t at = z > 17 ? 16 + rng(&s) % (z - 16) : 0; g[at] ^= (uint8_t)(1u << (rng(&s) % 8)); }
        else zz = rng(&s) % z;
        int r = (int)(i & 1);
        uint32_t p = (uint32_t)rng(&s), d = p;
        memset(o1, 0x5a, n ? n : 1); memset(o2, 0x5a, n ? n : 1);
        rel_local = 0; int e1 = b4_unpack_ex(g, zz, o1, n, th, SIZE_MAX, r ? rel : NULL, NULL); int n1 = rel_local;
        rel_local = 0; int e2 = b4_unpack_crc(g, zz, o2, n, th, SIZE_MAX, r ? rel : NULL, NULL, &d); int n2 = rel_local;
        if (e1 != e2 || n1 != n2) FAIL("fuzz verdict %s i=%ld kind=%d %d/%d rel %d/%d", file, i, kind, e1, e2, n1, n2);
        if (e2 && d != p) FAIL("fuzz crc changed %s i=%ld", file, i);
        if (!e2 && (fnv(o1, n) != fnv(o2, n) || d != oracle(p, o2, n))) FAIL("fuzz accepted differently %s i=%ld", file, i);
        kinds[kind][e2 ? 1 : 0]++;
        if (!e2 && memcmp(o2, x, n)) kinds[kind][2]++;
    }
    printf("fuzz %s p=%d t=%d: flip any accepted %ld refused %ld (wrong output %ld); flip payload %ld / %ld (%ld); "
           "trunc %ld / %ld (%ld)\n", file, policy, th, kinds[0][0], kinds[0][1], kinds[0][2], kinds[1][0], kinds[1][1],
           kinds[1][2], kinds[2][0], kinds[2][1], kinds[2][2]);
    free(x); free(fr); free(g); free(o1); free(o2);
    return nmut;
}

int main(int argc, char **argv) {
    tinit();
    if (oracle(0, (const uint8_t *)"123456789", 9) != 0xE3069283u) { printf("FAIL oracle check value\n"); return 1; }
    long cases = 0; const char *mode = argc > 1 ? argv[1] : "api";
    if (!strcmp(mode, "api")) cases = api(argc > 2 ? strtoull(argv[2], 0, 10) : 1);
    else if (!strcmp(mode, "conc")) cases = conc(argc > 2 ? strtoull(argv[2], 0, 10) : 1);
    else if (!strcmp(mode, "fuzz") && argc > 6) cases = fuzz(argv[2], atoi(argv[3]), atoi(argv[4]), atol(argv[5]), strtoull(argv[6], 0, 10));
    else { fprintf(stderr, "usage: sctest10 api SEED | conc SEED | fuzz FILE POLICY THREADS N SEED\n"); return 2; }
    (void)rel_count;
    if (fails) { printf("SCTEST10 FAIL %s fails=%ld cases=%ld\n", mode, fails, cases); return 1; }
    printf("SCTEST10 PASS %s cases=%ld\n", mode, cases);
    return 0;
}
