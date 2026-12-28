/* SPDX-License-Identifier: Apache-2.0
 *
 * ffz.c: verify:R10-review's frame-level differential fuzz (CLAUDE 2026-12-27 (verify:R10-review), new file, test
 * only, not Codex code). Compiled twice from the same source: against the base tree (claude/p4j-r9, no -DR10) and
 * against claude/p4j-r10 (-DR10). Both builds make the same seed inputs and the same mutations from one PRNG and print
 * one line per seed and per decode; the two outputs must be identical line for line (verify.sh diffs them).
 *
 *   base: b4_pack() for the seed frame; b4_unpack_ex() for every decode (release callback counted).
 *   R10:  b4_pack_crc() for the seed frame (also checks that it equals b4_pack()'s frame and that its CRC equals a
 *         bitwise CRC-32C oracle continued from a random previous value); b4_unpack_crc() for every decode (checks: on
 *         success the CRC equals the oracle over the output, on refusal *crc is untouched), plus b4_unpack_ex() on the
 *         same mutated frame at mode 0 (the same verdict and output as b4_unpack_crc()). Any such failure prints a
 *         "FAIL" line, which the base build never prints, so the diff shows it.
 *
 * What it attacks (lane SC): accept/refuse identical to the base on hostile frames (bit flips, header and CRC-word
 * damage, truncation, extension, zeroed runs, wrong caller length), the shared pass's value on every accepted frame,
 * *crc untouched on every refusal, the release() call count, at 1, 2 and 4 threads, for policies 0-12 (P4B1 frames
 * through pack_limited()'s own CRC statement, P4J1 and P4J2 frames through pack_j()'s, crc_par included at 3 and 4
 * encoder threads from 1 MiB), lengths on both sides of SC_MIN (64 KiB) and of the 1 MiB CRC-thread threshold.
 *
 *   ffz NSEEDMUL MUT [SEED]   (NSEEDMUL: how many passes over the seed table; MUT: mutations per seed)
 */
#include "frame.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t rs = 0x2545f4914f6cdd1dull;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

/* CRC-32C (Castagnoli, reflected), bitwise: crc = the value of the bytes before, 0 to start */
static uint32_t oracle(uint32_t crc, const uint8_t *p, size_t n) {
    uint32_t c = ~crc;
    for (; n; p++, n--) { c ^= *p; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0x82f63b78u & (0u - (c & 1))); }
    return ~c;
}
static uint64_t fnv(const uint8_t *p, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}
static void fill(uint8_t *x, size_t n, int kind) {
    static const char *w[] = {"the ", "of ", "and ", "compress ", "block ", "sorting ", "frame ", "x", "\n", "42 ",
                              "{\"id\":", "},", "<td>", "</td>"};
    size_t i = 0;
    switch (kind) {
    case 0: for (; i < n; i++) x[i] = (uint8_t)rnd(); break;
    case 1: while (i < n) { const char *s = w[rnd() % 14]; for (; *s && i < n; s++) x[i++] = (uint8_t)*s; } break;
    case 2: while (i < n) { uint8_t b = (uint8_t)rnd(); size_t r = 1 + rnd() % 300; for (; r && i < n; r--) x[i++] = b; } break;
    case 3: for (; i < n; i++) x[i] = (uint8_t)(i * 7 + (i >> 9)); break; /* smooth: DIFFERENCE/DELTA blocks */
    default: fill(x, n / 2, 1); fill(x + n / 2, n - n / 2, 0); break;
    }
}
static int rel_calls;
static void rel_cb(void *ctx) { (void)ctx; rel_calls++; }

static const size_t sizes[] = {0, 1, 300, 4095, 65535, 65536, 65537, 100000, 131072, 200003, 400000,
                               (1u << 20) - 1, (1u << 20) + 4097, (size_t)2500000};
#define NS (sizeof sizes / sizeof sizes[0])

/* one decode; prints the line both builds must agree on */
static void dec(const char *tag, const uint8_t *y, size_t z, size_t n, int mode, uint32_t prev) {
    static const int th[3] = {1, 4, 2}, rl[3] = {0, 1, 1};
    int t = th[mode], r = rl[mode];
    size_t cap = n ? n : 1;
    uint8_t *o = malloc(cap);
    if (!o) { printf("oom\n"); exit(2); }
    memset(o, 0xa5, cap);
    rel_calls = 0;
#ifdef R10
    uint32_t c = prev;
    int rc = b4_unpack_crc(y, z, o, n, t, SIZE_MAX, r ? rel_cb : NULL, NULL, &c);
    if (!rc && c != oracle(prev, o, n)) printf("FAIL %s mode %d: crc %08x want %08x\n", tag, mode, c, oracle(prev, o, n));
    if (rc && c != prev) printf("FAIL %s mode %d: refused but crc changed\n", tag, mode);
    if (mode == 0) { /* b4_unpack_ex() on the same input: the same verdict and bytes as b4_unpack_crc() */
        uint8_t *o2 = malloc(cap);
        memset(o2, 0xa5, cap);
        int rc2 = b4_unpack_ex(y, z, o2, n, t, SIZE_MAX, NULL, NULL);
        if (rc2 != rc || memcmp(o, o2, cap)) printf("FAIL %s: b4_unpack_ex rc %d vs b4_unpack_crc rc %d\n", tag, rc2, rc);
        free(o2);
    }
#else
    (void)prev;
    int rc = b4_unpack_ex(y, z, o, n, t, SIZE_MAX, r ? rel_cb : NULL, NULL);
#endif
    /* refused output content is compared at one thread only (several threads may stop at different blocks) */
    uint64_t h = rc && t > 1 ? 0 : fnv(o, cap);
    printf("%s m%d rc=%d rel=%d h=%016llx\n", tag, mode, rc, rel_calls, (unsigned long long)h);
    free(o);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: ffz NSEEDMUL MUT [SEED]\n"); return 1; }
    int mul = atoi(argv[1]), mut = atoi(argv[2]);
    if (argc > 3) rs ^= strtoull(argv[3], 0, 10) * 0x9e3779b97f4a7c15ull;
    long frames = 0, mutated = 0;
    for (int pass = 0; pass < mul; pass++) for (size_t si = 0; si < NS; si++) {
        size_t n = sizes[si];
        int kind = (int)(rnd() % 5), policy = (int)((pass * NS + si) % 13);
        static const int et[3] = {1, 3, 4};
        int t = et[(pass + si) % 3];
        uint32_t prev = (si & 1) ? (uint32_t)rnd() : 0;
        uint8_t *x = malloc(n ? n : 1);
        fill(x, n, kind);
        size_t cap = b4_bound(n);
        uint8_t *y = malloc(cap ? cap : 1);
#ifdef R10
        uint32_t c = prev;
        size_t z = b4_pack_crc(x, n, y, cap, policy, t, &c);
        {
            uint8_t *y0 = malloc(cap ? cap : 1);
            size_t z0 = b4_pack(x, n, y0, cap, policy, t);
            if (z0 != z || (z && memcmp(y0, y, z))) printf("FAIL seed %d/%zu: b4_pack_crc frame differs\n", pass, si);
            free(y0);
        }
        if (z && c != oracle(prev, x, n)) printf("FAIL seed %d/%zu: enc crc %08x want %08x\n", pass, si, c, oracle(prev, x, n));
        if (!z && c != prev) printf("FAIL seed %d/%zu: no frame but crc changed\n", pass, si);
#else
        size_t z = b4_pack(x, n, y, cap, policy, t);
#endif
        printf("S %d/%zu n=%zu kind=%d p=%d t=%d z=%zu h=%016llx\n", pass, si, n, kind, policy, t, z,
               (unsigned long long)fnv(y, z));
        frames++;
        if (!z) { free(x); free(y); continue; }
        char tag[96];
        snprintf(tag, sizeof tag, "D %d/%zu", pass, si);
        for (int m = 0; m < 3; m++) dec(tag, y, z, n, m, prev);
        int k = n >= (1u << 20) ? mut / 4 : mut;
        uint8_t *w = malloc(z + 64);
        for (int j = 0; j < k; j++) {
            size_t zw = z, nn = n;
            memcpy(w, y, z);
            int op = (int)(rnd() % 10);
            switch (op) {
            case 0: case 1: for (int b = 1 + (int)(rnd() % 3); b; b--) { size_t at = rnd() % z; w[at] ^= (uint8_t)(1u << (rnd() % 8)); } break;
            case 2: w[rnd() % (z < 16 ? z : 16)] ^= (uint8_t)(1u << (rnd() % 8)); break;           /* header */
            case 3: if (z >= 16) w[12 + rnd() % 4] ^= (uint8_t)(1u << (rnd() % 8)); break;         /* CRC word */
            case 4: w[rnd() % z] = (uint8_t)rnd(); break;
            case 5: zw = rnd() % z; break;                                                        /* truncated */
            case 6: { size_t e = 1 + rnd() % 64; for (size_t i = 0; i < e; i++) w[z + i] = (uint8_t)rnd(); zw = z + e; } break;
            case 7: { size_t at = rnd() % z, l = 1 + rnd() % 32; if (l > z - at) l = z - at; memset(w + at, 0, l); } break;
            case 8: nn = n ? n - 1 : 1; break;                                                    /* wrong caller length */
            default: if (z > 24) { size_t at = 16 + rnd() % (z - 16); w[at] ^= 0xff; } break;   /* body byte */
            }
            snprintf(tag, sizeof tag, "M %d/%zu/%d op%d", pass, si, j, op);
            int mode = (int)(rnd() % 3);
            dec(tag, w, zw, nn, mode, prev);
            mutated++;
        }
        free(w); free(x); free(y);
        fflush(stdout);
    }
    printf("END frames=%ld mutated=%ld\n", frames, mutated);
    return 0;
}
