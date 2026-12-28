/* SPDX-License-Identifier: Apache-2.0
 *
 * sc_crc_test.c: lane SC's CRC identity test (CLAUDE 2026-12-27 (lane SC), new file, not Codex code).
 * It checks, in one binary linked with this tree's frame.c, that
 *   1. b4_pack_crc() writes the frame b4_pack() writes, byte for byte (so the shared pass changes no frame word), and
 *      returns the CRC-32C the shell used to compute itself: oracle_more(prev, x, n), the shell's own chain
 *      (kwrap_p4j.h kw_crc32c() / kw_crc32c_more(), copied below) continued from any previous value prev; with prev 0
 *      it is kw_crc32c(x, n);
 *   2. b4_unpack_crc() decodes the frame exactly, with and without a release callback, and returns the same value;
 *      on a frame whose CRC word is damaged it refuses and leaves *crc as it was;
 *   3. chained over 1-4 segments of one buffer (the shell's running CRC across kwrap segments, here with small
 *      segments of random lengths), encode and decode give kw_crc32c() of the whole buffer;
 *   4. the same on whole files given on the command line (the panel), at the thread counts of SC_THREADS.
 * Inputs (generated, deterministic): every length 0..300, every length 65,536 +- 64 (crc.h P4J_CRC_MIN, frame.c
 * SC_MIN), 300 random lengths up to 2^20 and 2^20 itself; contents random, text-like, runs, or half text half random
 * (so RAW, stored-like and coded blocks all occur); policies 0-12 in turn; threads 1, 3 and 4 in turn.
 * Mode "big": 34 MiB and 40 MiB inputs (two blocks under policies 7-12) at 3 and 5 threads, where pack_j() starts its
 * CRC thread (crc_par) and sc_word() reuses its raw register.
 * Usage: sc_crc_test gen [SEED] | big | files FILE...     (SC_POLICIES="8 10", SC_THREADS="1 4" for files)
 * Prints one FAIL line per failure and "SCCRC PASS <mode> cases=N" at the end; exit 1 on any failure.
 */
#include "frame.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
static uint32_t oracle_more(uint32_t crc, const uint8_t *p, size_t n) { /* kwrap_p4j.h's chain */
    uint32_t c = ~crc;
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; memcpy(&v, p, 8); c = __crc32cd(c, v); }
    for (; n; p++, n--) c = __crc32cb(c, *p);
    return ~c;
}
#else
static uint32_t oracle_more(uint32_t crc, const uint8_t *p, size_t n) { /* bitwise, Castagnoli reflected */
    uint32_t c = ~crc;
    for (; n; p++, n--) { c ^= *p; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0x82f63b78u & (0u - (c & 1))); }
    return ~c;
}
#endif
uint32_t kolmo_crc32c(uint32_t crc, const void *buf, size_t len); /* frame.c's, a second oracle */

static uint64_t rs = 88172645463325252ull;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static long cases, fails;
static int rel_calls;
static void rel_cb(void *ctx) { (void)ctx; rel_calls++; }
#define FAIL(...) do { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } while (0)

static void fill(uint8_t *x, size_t n, int kind) {
    static const char *w[] = {"the ", "of ", "and ", "compress ", "block ", "sorting ", "frame ", "x", "\n", "42 "};
    size_t i = 0;
    switch (kind) {
    case 0: for (; i < n; i++) x[i] = (uint8_t)rnd(); break;
    case 1: while (i < n) { const char *s = w[rnd() % 10]; for (; *s && i < n; s++) x[i++] = (uint8_t)*s; } break;
    case 2: while (i < n) { uint8_t b = (uint8_t)rnd(); size_t r = 1 + rnd() % 300; for (; r && i < n; r--) x[i++] = b; } break;
    default: fill(x, n / 2, 1); fill(x + n / 2, n - n / 2, 0); break;
    }
}

/* one input: frame identity, both CRCs, decode with and without release, damaged CRC word */
static void one(const uint8_t *x, size_t n, int policy, int threads, uint32_t prev, const char *what) {
    size_t cap = b4_bound(n);
    if (!cap) return; /* above B4_MAX: not a single frame */
    uint8_t *y0 = malloc(cap), *y1 = malloc(cap), *o = malloc(n ? n : 1);
    if (!y0 || !y1 || !o) { FAIL("oom"); exit(2); }
    cases++;
    size_t z0 = b4_pack(x, n, y0, cap, policy, threads);
    uint32_t c = prev;
    size_t z1 = b4_pack_crc(x, n, y1, cap, policy, threads, &c);
    uint32_t want = oracle_more(prev, x, n);
    if (z0 != z1 || (z0 && memcmp(y0, y1, z0))) FAIL("%s n=%zu p=%d t=%d frame differs (z %zu / %zu)", what, n, policy, threads, z0, z1);
    else if (!z1) { if (c != prev) FAIL("%s n=%zu p=%d t=%d no frame but crc changed", what, n, policy, threads); }
    else {
        if (c != want) FAIL("%s n=%zu p=%d t=%d enc crc %08x want %08x", what, n, policy, threads, c, want);
        if (!prev && (c != oracle_more(0, x, n) || c != kolmo_crc32c(0, x, n))) FAIL("%s n=%zu enc crc vs kw_crc32c", what, n);
        for (int r = 0; r < 2; r++) {
            uint32_t d = prev;
            rel_calls = 0;
            memset(o, 0xa5, n ? n : 1);
            int rc = b4_unpack_crc(y1, z1, o, n, threads, SIZE_MAX, r ? rel_cb : NULL, NULL, &d);
            if (rc || (n && memcmp(o, x, n))) FAIL("%s n=%zu p=%d t=%d rel=%d decode rc %d", what, n, policy, threads, r, rc);
            else if (d != want) FAIL("%s n=%zu p=%d t=%d rel=%d dec crc %08x want %08x", what, n, policy, threads, r, d, want);
            if (r && rel_calls > 1) FAIL("%s release called %d times", what, rel_calls);
        }
        if (b4_unpack(y1, z1, o, n, threads) || (n && memcmp(o, x, n))) FAIL("%s n=%zu b4_unpack", what, n);
        /* damaged frame CRC word (bytes 12-15 of every P4B1/P4J frame): refused, *crc untouched */
        y1[12 + rnd() % 4] ^= (uint8_t)(1u << (rnd() % 8));
        uint32_t d = prev ^ 0x5a5a5a5au;
        int rc = b4_unpack_crc(y1, z1, o, n, threads, SIZE_MAX, NULL, NULL, &d);
        if (!rc) FAIL("%s n=%zu p=%d t=%d damaged CRC word accepted", what, n, policy, threads);
        if (d != (prev ^ 0x5a5a5a5au)) FAIL("%s n=%zu damaged: crc changed", what, n);
    }
    free(y0); free(y1); free(o);
}

/* the shell's running CRC over k segments of x (cut at random points), encode and decode */
static void chained(const uint8_t *x, size_t n, int k, int policy, int threads) {
    size_t cut[6] = {0};
    cut[k] = n;
    for (int i = 1; i < k; i++) cut[i] = rnd() % (n + 1);
    for (int i = 1; i < k; i++) for (int j = i + 1; j < k; j++) if (cut[j] < cut[i]) { size_t t = cut[i]; cut[i] = cut[j]; cut[j] = t; }
    uint32_t ce = 0, cd = 0;
    int ok = 1;
    cases++;
    for (int i = 0; i < k; i++) {
        size_t len = cut[i + 1] - cut[i], cap = b4_bound(len);
        uint8_t *y = malloc(cap), *o = malloc(len ? len : 1);
        size_t z = b4_pack_crc(x + cut[i], len, y, cap, policy, threads, &ce);
        if (!z) ce = oracle_more(ce, x + cut[i], len); /* the shell's fallback */
        else if (b4_unpack_crc(y, z, o, len, threads, SIZE_MAX, NULL, NULL, &cd) || (len && memcmp(o, x + cut[i], len))) ok = 0;
        if (!z) cd = oracle_more(cd, x + cut[i], len);
        free(y); free(o);
    }
    uint32_t want = oracle_more(0, x, n);
    if (!ok || ce != want || cd != want) FAIL("chained n=%zu k=%d p=%d t=%d enc %08x dec %08x want %08x", n, k, policy, threads, ce, cd, want);
}

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    const char *mode = argv[1];
    static const int tc[3] = {1, 3, 4};
    if (!strcmp(mode, "gen")) {
        if (argc > 2) rs ^= strtoull(argv[2], 0, 10) * 0x9e3779b97f4a7c15ull;
        size_t lens[1000];
        int m = 0;
        for (size_t i = 0; i <= 300; i++) lens[m++] = i;
        for (size_t i = 65536 - 64; i <= 65536 + 64; i++) lens[m++] = i;
        for (int i = 0; i < 300; i++) lens[m++] = rnd() % ((1u << 20) + 1);
        lens[m++] = 1u << 20;
        uint8_t *x = malloc((1u << 20) + 1);
        for (int i = 0; i < m; i++) {
            size_t n = lens[i];
            fill(x, n, (int)(rnd() % 4));
            int policy = i % 13, threads = tc[i % 3];
            uint32_t prev = i & 1 ? (uint32_t)rnd() : 0;
            one(x, n, policy, threads, prev, "gen");
        }
        for (int i = 0; i < 60; i++) {
            size_t n = rnd() % ((1u << 20) + 1);
            fill(x, n, (int)(rnd() % 4));
            chained(x, n, 1 + i % 4, 7 + i % 6, tc[i % 3]);
        }
        free(x);
    } else if (!strcmp(mode, "big")) {
        static const size_t bn[2] = {(size_t)34 << 20, (size_t)40 << 20};
        for (int b = 0; b < 2; b++) {
            uint8_t *x = malloc(bn[b]);
            fill(x, bn[b], b ? 3 : 1);
            for (int t = 3; t <= 5; t += 2) {
                one(x, bn[b], b ? 8 : 10, t, 0, "big");
                one(x, bn[b], b ? 10 : 8, t, 0x12345678u, "big");
            }
            chained(x, bn[b], 3, 8, 3);
            free(x);
        }
    } else if (!strcmp(mode, "files")) {
        const char *pe = getenv("SC_POLICIES"), *te = getenv("SC_THREADS");
        for (int a = 2; a < argc; a++) {
            FILE *f = fopen(argv[a], "rb");
            if (!f) { FAIL("cannot read %s", argv[a]); continue; }
            fseek(f, 0, SEEK_END);
            size_t n = (size_t)ftell(f);
            fseek(f, 0, SEEK_SET);
            uint8_t *x = malloc(n ? n : 1);
            if (fread(x, 1, n, f) != n) { FAIL("short read %s", argv[a]); fclose(f); free(x); continue; }
            fclose(f);
            char pl[64], tl[64];
            snprintf(pl, sizeof pl, "%s", pe ? pe : "8 10");
            for (char *p = strtok(pl, " "); p; p = strtok(NULL, " ")) {
                int policy = atoi(p);
                snprintf(tl, sizeof tl, "%s", te ? te : "1 4");
                char *save;
                for (char *t = strtok_r(tl, " ", &save); t; t = strtok_r(NULL, " ", &save)) one(x, n, policy, atoi(t), 0, argv[a]);
            }
            chained(x, n, 2 + (int)(n % 3), 8, 1);
            free(x);
            fflush(stdout);
        }
    } else return 1;
    printf("SCCRC %s %s cases=%ld fails=%ld\n", fails ? "FAIL" : "PASS", mode, cases, fails);
    return fails ? 1 : 0;
}
