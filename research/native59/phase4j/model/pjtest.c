/* SPDX-License-Identifier: Apache-2.0
 *
 * pjtest.c: tests for the PJM second-stage model probe (pjm.c).
 *
 * WHAT: three test modes (four in the pjtest-seg build), each printing one line per unit of work and a final
 *       PASS or FAIL line.
 *         pjtest roundtrip FILE...        every FILE is a block-sorted string (one block, as pjbwt writes it).
 *                                         For each preset: encode, decode, compare. For blocks up to 8 MiB also:
 *                                         a capacity of exactly the stream length must succeed with the same
 *                                         bytes, and one byte less must be refused. CLAUDE 2026-12-17
 *                                         (lane G): for blocks of several segments also the same bytes at four
 *                                         threads and an exact decode at four threads (in every mode).
 *         pjtest seeds COUNT [LARGE]      COUNT generated inputs of 0..4096 bytes and LARGE (default COUNT/64)
 *                                         of 131072..400000 bytes (the size from which the symbol tree is shaped
 *                                         and sent in the stream), same checks, every preset.
 *         pjtest corrupt COUNT FILE...    for each FILE: take the block, or its first 256 KiB when it is larger
 *                                         (so that a few hundred decodes per file stay affordable; 256 KiB is
 *                                         above the size from which the tree is shaped), encode it with each
 *                                         preset in turn and damage the stream COUNT times: bit flips, byte
 *                                         changes, truncation, appended bytes, overwritten ranges, a changed
 *                                         first byte, and a wrong block length. The decoder must refuse or
 *                                         return bytes; it must not touch memory outside its buffers.
 *       How memory safety is checked: the stream is handed to the decoder in an allocation of exactly its
 *       length and the output buffer has 64 guard bytes on each side that are verified after every call. Built
 *       with AddressSanitizer and UndefinedBehaviorSanitizer (test.sh does both builds) any read or write
 *       outside either buffer, and any undefined arithmetic, stops the run.
 *         pjtest segments COUNT           CLAUDE 2026-12-17 (lane G): only in a build with a small segment size
 *                                         (-DPJM_SEG_BYTES=4096: build.sh's pjtest-seg and pjtest-seg-san).
 *                                         COUNT generated inputs of 0..10 segments, every K = 1..8: same bytes
 *                                         at 1, 2, 3, 4 and 8 threads, capacity checks at 1 and 4 threads, exact
 *                                         decode at 1..8 threads, damaged segment tables refused (see
 *                                         mode_segments()).
 *       CLAUDE 2026-12-17 (lane G): in the pjtest-seg build the other modes reach K > 1 too (their inputs of
 *       4 KiB and more are cut into 4 KiB segments), so seeds, roundtrip and corrupt also test segmented streams.
 * WHO:  Claude, 2026-12-17, lane D of the native codec performance programme. New file.
 * SOURCES: none beyond pjm.h. The generator is SplitMix64 (Steele, Lea and Flood, "Fast splittable pseudorandom
 *       number generators", OOPSLA 2014), written from its published three-line definition.
 *
 * Exit status: 0 when everything passed, 1 on a usage error, 3 when any check failed.
 */
#include "pjm.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { GUARD = 64, CAP_CHECK_MAX = 8 << 20, CORRUPT_PREFIX = 256 << 10 };
static const int PRESETS[5] = {PJM_LITE, PJM_MIX, PJM_FAST, PJM_STRONG, PJM_AUTO};
static const char *const PRESET_NAME[5] = {"lite", "mix", "fast", "strong", "auto"};

static uint64_t rng_state;
static uint64_t rnd(void) {
    uint64_t z = (rng_state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
static uint32_t below(uint32_t m) { return m ? (uint32_t)(rnd() % m) : 0; }

static void *must(size_t bytes) {
    void *p = malloc(bytes ? bytes : 1);
    if (!p) { fprintf(stderr, "pjtest: out of memory\n"); exit(2); }
    return p;
}
static uint8_t *load(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) { perror(path); exit(2); }
    uint8_t *x = must((size_t)size);
    if (fread(x, 1, (size_t)size, f) != (size_t)size) { perror(path); exit(2); }
    fclose(f);
    *n = (size_t)size;
    return x;
}
static const char *base(const char *path) {
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

/* Decode into a buffer with guard bytes on both sides. Returns pjm_dec's result; *guard_ok says whether the
 * guards survived. The stream is copied into an allocation of exactly z bytes so that a sanitizer build sees
 * any read past its end. */
static int guarded_dec(const uint8_t *stream, size_t z, uint8_t *frame, size_t n, int *guard_ok) {
    uint8_t *in = must(z);
    memcpy(in, stream, z);
    memset(frame, 0xA5, GUARD);
    memset(frame + GUARD + n, 0x5A, GUARD);
    int rc = pjm_dec(in, z, frame + GUARD, n);
    free(in);
    *guard_ok = 1;
    for (size_t i = 0; i < GUARD; i++)
        if (frame[i] != 0xA5 || frame[GUARD + n + i] != 0x5A) *guard_ok = 0;
    return rc;
}

/* One input, one preset: round trip, and optionally the two capacity checks. Returns the stream length, or 0
 * after printing what failed. */
static size_t check_one(const uint8_t *x, size_t n, int preset, int cap_checks, uint8_t *y, size_t cap,
                        uint8_t *frame, const char *what) {
    size_t z = pjm_enc_preset(x, n, y, cap, preset);
    if (!z) { printf("FAIL %s: encoder returned 0 with capacity %zu\n", what, cap); return 0; }
    if (z > cap) { printf("FAIL %s: encoder claims %zu bytes in capacity %zu\n", what, z, cap); return 0; }
    int guard_ok;
    int rc = guarded_dec(y, z, frame, n, &guard_ok);
    if (!guard_ok) { printf("FAIL %s: decoder wrote outside its buffer\n", what); return 0; }
    if (rc) { printf("FAIL %s: decoder refused a correct stream\n", what); return 0; }
    if (n && memcmp(x, frame + GUARD, n)) { printf("FAIL %s: round trip differs\n", what); return 0; }
    /* CLAUDE 2026-12-17 (lane G): the same stream at four threads, and its decode at four threads (only blocks of
     * several segments use them; pjm_segments()) */
    if (pjm_segments(n) > 1) {
        uint8_t *y4 = must(cap);
        int err = 0;
        size_t z4 = pjm_enc_t(x, n, y4, cap, preset, NULL, &err, 4);
        int same = z4 == z && !memcmp(y4, y, z);
        free(y4);
        if (!same) { printf("FAIL %s: four threads wrote other bytes\n", what); return 0; }
        memset(frame, 0xA5, GUARD);
        memset(frame + GUARD + n, 0x5A, GUARD);
        rc = pjm_dec_t(y, z, frame + GUARD, n, 4);
        for (size_t i = 0; i < GUARD; i++) rc |= frame[i] != 0xA5 || frame[GUARD + n + i] != 0x5A;
        if (rc || memcmp(x, frame + GUARD, n)) { printf("FAIL %s: four-thread decode\n", what); return 0; }
    }
    if (cap_checks) {
        uint8_t *tight = must(z + GUARD);
        memset(tight + z, 0xC3, GUARD);
        size_t z2 = pjm_enc_preset(x, n, tight, z, preset);
        int same = z2 == z && !memcmp(tight, y, z);
        for (size_t i = 0; i < GUARD; i++) same &= tight[z + i] == 0xC3;
        size_t z3 = z > 1 ? pjm_enc_preset(x, n, tight, z - 1, preset) : 0;
        for (size_t i = 0; i < GUARD; i++) same &= tight[z + i] == 0xC3;
        free(tight);
        if (!same) { printf("FAIL %s: exact capacity gave a different result or wrote past it\n", what); return 0; }
        if (z3) { printf("FAIL %s: capacity %zu accepted for a %zu byte stream\n", what, z - 1, z); return 0; }
    }
    return z;
}

static int mode_roundtrip(int argc, char **argv) {
    int bad = 0;
    for (int a = 0; a < argc; a++) {
        size_t n;
        uint8_t *x = load(argv[a], &n);
        size_t cap = pjm_bound(n);
        uint8_t *y = must(cap), *frame = must(n + 2 * GUARD);
        size_t z[5];
        int ok = 1;
        for (int p = 0; p < 5; p++) {
            char what[600];
            snprintf(what, sizeof what, "%s preset %s", base(argv[a]), PRESET_NAME[p]);
            z[p] = check_one(x, n, PRESETS[p], n <= CAP_CHECK_MAX, y, cap, frame, what);
            if (!z[p]) ok = 0;
        }
        printf("%s roundtrip %s n %zu lite %zu mix %zu fast %zu strong %zu auto %zu%s\n", ok ? "ok" : "FAIL",
               base(argv[a]), n, z[0], z[1], z[2], z[3], z[4], n <= CAP_CHECK_MAX ? " +capacity" : "");
        fflush(stdout);
        bad |= !ok;
        free(x); free(y); free(frame);
    }
    return bad;
}

/* Generated inputs. The shapes are chosen to reach every part of the model: one symbol, two symbols, the full
 * alphabet, long runs, short runs, skewed and flat symbol frequencies, and context-like stretches with a small
 * local alphabet (what a block-sorted string looks like). */
static void generate(uint8_t *x, size_t n, unsigned kind) {
    switch (kind % 8) {
    case 0: { /* uniform over an alphabet of 1..256 symbols */
        uint32_t alpha = 1 + below(256), offset = below(256);
        for (size_t i = 0; i < n; i++) x[i] = (uint8_t)(offset + below(alpha));
        break;
    }
    case 1: { /* runs with a geometric-like length */
        uint32_t mean = 1 + below(300), alpha = 1 + below(256);
        for (size_t i = 0; i < n;) {
            uint8_t c = (uint8_t)below(alpha);
            size_t len = 1 + below(2 * mean);
            for (; len && i < n; len--) x[i++] = c;
        }
        break;
    }
    case 2: { /* skewed: the minimum of k draws */
        uint32_t k = 2 + below(6);
        for (size_t i = 0; i < n; i++) {
            uint32_t v = 255;
            for (uint32_t j = 0; j < k; j++) { uint32_t d = below(256); if (d < v) v = d; }
            x[i] = (uint8_t)v;
        }
        break;
    }
    case 3: { /* stretches with a small local alphabet, like sorted contexts */
        for (size_t i = 0; i < n;) {
            uint8_t local[4] = {(uint8_t)below(256), (uint8_t)below(256), (uint8_t)below(256), (uint8_t)below(256)};
            size_t len = 1 + below(400);
            uint32_t bias = 1 + below(8);
            for (; len && i < n; len--) x[i++] = local[below(bias) ? 0 : below(4)];
        }
        break;
    }
    case 4: memset(x, (int)below(256), n); break; /* one symbol */
    case 5: { /* two symbols alternating with rare breaks */
        uint8_t a = (uint8_t)below(256), b = (uint8_t)below(256);
        for (size_t i = 0; i < n; i++) x[i] = below(50) ? ((i & 1) ? a : b) : (uint8_t)below(256);
        break;
    }
    case 6: for (size_t i = 0; i < n; i++) x[i] = (uint8_t)(i >> below(4)); break; /* ramps */
    default: { /* very long runs: exercises large length exponents */
        for (size_t i = 0; i < n;) {
            uint8_t c = (uint8_t)below(256);
            size_t len = 1 + below(1u << (1 + below(18)));
            for (; len && i < n; len--) x[i++] = c;
        }
        break;
    }
    }
}

static int mode_seeds(long count, long large) {
    int bad = 0;
    size_t biggest = 400000, cap = pjm_bound(biggest);
    uint8_t *x = must(biggest), *y = must(cap), *frame = must(biggest + 2 * GUARD);
    unsigned long long total_in = 0, total_out = 0;
    for (long s = 0; s < count + large && !bad; s++) {
        rng_state = 0x5EED0000u + (uint64_t)s;
        int is_large = s >= count;
        /* sizes 0..64 come up often on purpose: empty, one byte and tiny blocks are where edge cases live */
        size_t n = is_large ? 131072 + below(400000 - 131072 + 1) : (s % 4 == 0 ? below(65) : below(4097));
        unsigned kind = (unsigned)below(8);
        generate(x, n, kind);
        for (int p = 0; p < 5; p++) {
            char what[96];
            snprintf(what, sizeof what, "seed %ld kind %u n %zu preset %s", s, kind % 8, n, PRESET_NAME[p]);
            size_t z = check_one(x, n, PRESETS[p], 1, y, cap, frame, what);
            if (!z) { bad = 1; break; }
            total_in += n; total_out += z;
        }
    }
    printf("%s seeds: %ld small (0..4096 bytes) and %ld large (131072..400000 bytes), 5 presets each, "
           "%llu bytes in, %llu out\n", bad ? "FAIL" : "ok", count, large, total_in, total_out);
    free(x); free(y); free(frame);
    return bad;
}

static int mode_corrupt(long count, int argc, char **argv) {
    int bad = 0;
    for (int a = 0; a < argc; a++) {
        size_t n;
        uint8_t *x = load(argv[a], &n);
        if (n > CORRUPT_PREFIX) n = CORRUPT_PREFIX;
        size_t cap = pjm_bound(n);
        uint8_t *good[4], *y = must(cap + 64), *frame = must(n + 1 + 2 * GUARD);
        size_t zg[4];
        for (int p = 0; p < 4; p++) {
            good[p] = must(cap);
            zg[p] = pjm_enc_preset(x, n, good[p], cap, PRESETS[p]);
            if (!zg[p]) { printf("FAIL %s: encoder returned 0\n", base(argv[a])); bad = 1; }
        }
        long refused = 0, same = 0, differ = 0, guard_fail = 0, unchanged = 0;
        rng_state = 0xC0221ull + (uint64_t)a * 7919u;
        for (long i = 0; i < count && !bad; i++) {
            int p = (int)(i % 4);
            size_t z = zg[p], nn = n;
            memcpy(y, good[p], z);
            switch (below(9)) {
            case 0: y[below((uint32_t)z)] ^= (uint8_t)(1u << below(8)); break;            /* one bit anywhere */
            case 1: y[below(z < 64 ? (uint32_t)z : 64)] ^= (uint8_t)(1u << below(8)); break; /* one bit early */
            case 2: y[below((uint32_t)z)] = (uint8_t)below(256); break;                   /* one byte */
            case 3: z = below((uint32_t)z + 1); break;                                    /* truncated, 0 included */
            case 4: { uint32_t extra = 1 + below(64); for (uint32_t j = 0; j < extra; j++) y[z + j] = (uint8_t)below(256); z += extra; break; }
            case 5: { /* a range overwritten with zeros, ones or noise */
                size_t at = below((uint32_t)z), len = 1 + below(32);
                uint32_t how = below(3);
                for (size_t j = at; j < at + len && j < z; j++) y[j] = how == 0 ? 0 : how == 1 ? 255 : (uint8_t)below(256);
                break;
            }
            case 6: y[0] = (uint8_t)below(256); break;                                    /* first byte: preset, flags */
            case 7: nn = below(3) == 0 ? 0 : n > 1 && below(2) ? n - 1 : n + 1; break;    /* right stream, wrong length */
            default: { /* several independent bit flips */
                uint32_t flips = 2 + below(6);
                for (uint32_t j = 0; j < flips; j++) y[below((uint32_t)z)] ^= (uint8_t)(1u << below(8));
                break;
            }
            }
            /* a mutation can leave the stream as it was (a byte replaced by itself): count it apart, so that
             * "decoded-to-original" below means a DIFFERENT stream that still decoded to the original bytes */
            if (z == zg[p] && nn == n && !memcmp(y, good[p], z)) { unchanged++; continue; }
            int guard_ok;
            int rc = guarded_dec(y, z, frame, nn, &guard_ok);
            if (!guard_ok) guard_fail++;
            if (rc) refused++;
            else if (nn == n && !memcmp(frame + GUARD, x, n)) same++;
            else differ++;
        }
        if (guard_fail) bad = 1;
        printf("%s corrupt %s n %zu tried %ld unchanged %ld refused %ld decoded-to-original %ld decoded-to-other %ld guard-damage %ld\n",
               guard_fail ? "FAIL" : "ok", base(argv[a]), n, count, unchanged, refused, same, differ, guard_fail);
        fflush(stdout);
        for (int p = 0; p < 4; p++) free(good[p]);
        free(x); free(y); free(frame);
    }
    return bad;
}

#ifdef PJM_SEG_BYTES
#define PJM_SEG_BYTES_TEST ((size_t)(PJM_SEG_BYTES))
/* CLAUDE 2026-12-17 (lane G): segments (stream version 2, pjm.c "STREAM"). Built with a small segment size
 * (-DPJM_SEG_BYTES=4096, build.sh: pjtest-seg) so that every K = 1..8 is reached with inputs of a few KiB.
 * For each generated input and preset:
 *   - K = pjm_segments(n) is the formula of pjm.c and byte 0 says it;
 *   - the encoder writes the same bytes at 1, 2, 3, 4 and 8 threads, also at exactly the stream's capacity, and
 *     refuses one byte less, at one thread and at four;
 *   - the decoder returns the input at 1, 2, 3, 4 and 8 threads (guard bytes checked);
 *   - damaged segment tables are refused: every K other than the right one, a shaped flag for a segment
 *     beyond K-1, the reserved bit 3 of byte 0, version 1's first byte, each segment length set to 0..3, to more than the
 *     stream holds, and to 0xFFFFFFFF, and the stream cut inside the table; each length moved by one byte either
 *     way must be refused or decode without damage (counted).
 * Inputs: the shapes of generate(), and on purpose runs that cross segment boundaries, a symbol that occurs in
 * one segment only, and blocks of one symbol. */
static int guarded_dec_t(const uint8_t *stream, size_t z, uint8_t *frame, size_t n, int threads, int *guard_ok) {
    uint8_t *in = must(z ? z : 1);
    memcpy(in, stream, z);
    memset(frame, 0xA5, GUARD);
    memset(frame + GUARD + n, 0x5A, GUARD);
    int rc = pjm_dec_t(in, z, frame + GUARD, n, threads);
    free(in);
    *guard_ok = 1;
    for (size_t i = 0; i < GUARD; i++)
        if (frame[i] != 0xA5 || frame[GUARD + n + i] != 0x5A) *guard_ok = 0;
    return rc;
}
/* must be refused, and must not write outside the output buffer */
static int must_refuse(const uint8_t *s, size_t z, uint8_t *frame, size_t n, const char *what, const char *how) {
    int guard_ok, bad = 0;
    for (int t = 1; t <= 4; t *= 4) {
        int rc = guarded_dec_t(s, z, frame, n, t, &guard_ok);
        if (!guard_ok || !rc) {
            printf("FAIL %s: %s was %s at %d thread(s)\n", what, how, guard_ok ? "accepted" : "written outside", t);
            bad = 1;
        }
    }
    return bad;
}
static int mode_segments(long count) {
    const size_t seg = PJM_SEG_BYTES_TEST, biggest = 10 * seg;
    const size_t cap = pjm_bound(biggest);
    uint8_t *x = must(biggest), *y = must(cap), *y2 = must(cap + GUARD), *d = must(cap);
    uint8_t *frame = must(biggest + 2 * GUARD);
    int bad = 0;
    long perK[9] = {0}, damaged = 0, refused_pm1 = 0, decoded_pm1 = 0;
    for (long s = 0; s < count && !bad; s++) {
        rng_state = 0x5E650000u + (uint64_t)s;
        /* sizes around every multiple of the segment size, 0 .. 10 segments */
        size_t n = (size_t)below(11) * seg;
        if (below(3)) { /* within 32 bytes of the multiple, either side */
            const int64_t m = (int64_t)n + (int64_t)below(65) - 32;
            n = m < 0 ? 0 : (size_t)m > biggest ? biggest : (size_t)m;
        }
        unsigned kind = (unsigned)below(11);
        if (kind < 8) {
            generate(x, n, kind);
        } else if (kind == 8) { /* runs across every boundary: long runs of few symbols */
            for (size_t i = 0; i < n;) {
                uint8_t c = (uint8_t)below(3);
                size_t len = 1 + below((uint32_t)seg * 2);
                for (; len && i < n; len--) x[i++] = c;
            }
        } else if (kind == 9) { /* a symbol that occurs in one segment only */
            generate(x, n, 3);
            if (n) {
                size_t K = pjm_segments(n), k = below((uint32_t)K), lo = n * k / K, hi = n * (k + 1) / K;
                for (size_t i = 0; i < n; i++) if (x[i] == 0xEE) x[i] = 0xED;
                for (size_t i = lo; i < hi; i += 1 + below(64)) x[i] = 0xEE;
            }
        } else { /* one symbol */
            memset(x, (int)below(256), n);
        }
        const size_t K = pjm_segments(n);
        const size_t want = n / seg < 1 ? 1 : n / seg > 8 ? 8 : n / seg;
        if (K != want) {
            printf("FAIL seg %ld: pjm_segments(%zu) = %zu, expected %zu\n", s, n, K, want);
            bad = 1;
            break;
        }
        perK[K]++;
        for (int p = 0; p < 5 && !bad; p++) {
            char what[128];
            snprintf(what, sizeof what, "seg %ld kind %u n %zu K %zu preset %s", s, kind, n, K, PRESET_NAME[p]);
            int err = 0;
            size_t z = pjm_enc_t(x, n, y, cap, PRESETS[p], NULL, &err, 1);
            if (!z || err) { printf("FAIL %s: encoder returned 0\n", what); bad = 1; break; }
            if (n && (((y[0] >> 4) & 7) + 1u != K || !(y[0] & 0x80))) {
                printf("FAIL %s: byte 0 %02x\n", what, y[0]);
                bad = 1;
                break;
            }
            static const int TH[5] = {1, 2, 3, 4, 8};
            for (int t = 1; t < 5 && !bad; t++) {
                size_t z2 = pjm_enc_t(x, n, d, cap, PRESETS[p], NULL, &err, TH[t]);
                if (z2 != z || memcmp(d, y, z)) {
                    printf("FAIL %s: %d threads wrote other bytes\n", what, TH[t]);
                    bad = 1;
                }
            }
            for (int t = 1; t <= 4 && !bad; t *= 4) { /* exact capacity and one byte less, 1 and 4 threads */
                memset(y2 + z, 0xC3, GUARD);
                size_t z2 = pjm_enc_t(x, n, y2, z, PRESETS[p], NULL, &err, t);
                int same = z2 == z && !memcmp(y2, y, z);
                size_t z3 = z > 1 ? pjm_enc_t(x, n, y2, z - 1, PRESETS[p], NULL, &err, t) : 0;
                for (size_t i = 0; i < GUARD; i++) same &= y2[z + i] == 0xC3;
                if (!same || z3) { printf("FAIL %s: capacity checks at %d threads\n", what, t); bad = 1; }
            }
            for (int t = 0; t < 5 && !bad; t++) {
                int guard_ok, rc = guarded_dec_t(y, z, frame, n, TH[t], &guard_ok);
                if (!guard_ok || rc || (n && memcmp(frame + GUARD, x, n))) {
                    printf("FAIL %s: decode at %d threads (rc %d, guards %d)\n", what, TH[t], rc, guard_ok);
                    bad = 1;
                }
            }
            if (bad || !n) continue;
            /* damaged headers */
            const size_t hdr = K > 1 ? 2 + 4 * (K - 1) : 1;
            char how[96];
            for (unsigned k2 = 1; k2 <= 8 && !bad; k2++) {
                if (k2 == K) continue;
                memcpy(d, y, z);
                d[0] = (uint8_t)((d[0] & 0x8F) | (k2 - 1) << 4);
                snprintf(how, sizeof how, "K %u instead of %zu", k2, K);
                bad |= must_refuse(d, z, frame, n, what, how);
                damaged++;
            }
            for (unsigned b = (unsigned)K - 1; K > 1 && b < 8 && !bad; b++) { /* byte 1: segments 1..K-1 */
                memcpy(d, y, z);
                d[1] |= (uint8_t)(1u << b);
                bad |= must_refuse(d, z, frame, n, what, "a shaped-mask bit at or above K");
                damaged++;
            }
            memcpy(d, y, z);
            d[0] |= 8u;
            bad |= must_refuse(d, z, frame, n, what, "the reserved bit 3 of byte 0");
            damaged++;
            memcpy(d, y, z);
            d[0] = (uint8_t)(0x40 | (y[0] & 3));
            bad |= must_refuse(d, z, frame, n, what, "a version 1 first byte");
            damaged++;
            for (size_t cut = 0; cut < hdr + 4 && cut < z && !bad; cut++) {
                bad |= must_refuse(y, cut, frame, n, what, "a stream cut inside the segment table");
                damaged++;
            }
            for (size_t k = 0; k + 1 < K && !bad; k++) {
                const uint8_t *q = y + 2 + 4 * k;
                const uint32_t len = (uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24;
                const uint32_t vals[7] = {0, 1, 2, 3, (uint32_t)z, 0xFFFFFFFFu, (uint32_t)(z - hdr)};
                for (int v = 0; v < 7 && !bad; v++) {
                    memcpy(d, y, z);
                    for (int i = 0; i < 4; i++) d[2 + 4 * k + i] = (uint8_t)(vals[v] >> (8 * i));
                    snprintf(how, sizeof how, "segment %zu length %u (was %u)", k, vals[v], len);
                    bad |= must_refuse(d, z, frame, n, what, how);
                    damaged++;
                }
                for (int delta = -1; delta <= 1 && !bad; delta += 2) {
                    memcpy(d, y, z);
                    const uint32_t nl = len + (uint32_t)delta;
                    for (int i = 0; i < 4; i++) d[2 + 4 * k + i] = (uint8_t)(nl >> (8 * i));
                    int guard_ok, rc = guarded_dec_t(d, z, frame, n, 1, &guard_ok);
                    if (!guard_ok) {
                        printf("FAIL %s: segment %zu length %+d wrote outside\n", what, k, delta);
                        bad = 1;
                    }
                    if (rc) refused_pm1++;
                    else decoded_pm1++;
                }
            }
        }
    }
    printf("%s segments: %ld inputs, by K:", bad ? "FAIL" : "ok", count);
    for (int k = 1; k <= 8; k++) printf(" %d:%ld", k, perK[k]);
    printf(", %ld damaged tables refused, lengths moved by one byte: %ld refused, %ld decoded without damage\n",
           damaged, refused_pm1, decoded_pm1);
    free(x); free(y); free(y2); free(d); free(frame);
    return bad;
}
#endif

int main(int argc, char **argv) {
    int bad;
    if (argc >= 3 && !strcmp(argv[1], "roundtrip")) {
        bad = mode_roundtrip(argc - 2, argv + 2);
    } else if (argc >= 3 && !strcmp(argv[1], "seeds")) {
        long count = strtol(argv[2], NULL, 10);
        long large = argc > 3 ? strtol(argv[3], NULL, 10) : count / 64;
        if (count < 0 || large < 0) return 1;
        bad = mode_seeds(count, large);
    } else if (argc >= 4 && !strcmp(argv[1], "corrupt")) {
        long count = strtol(argv[2], NULL, 10);
        if (count < 0) return 1;
        bad = mode_corrupt(count, argc - 3, argv + 3);
#ifdef PJM_SEG_BYTES
    } else if (argc >= 3 && !strcmp(argv[1], "segments")) { /* CLAUDE 2026-12-17 (lane G) */
        long count = strtol(argv[2], NULL, 10);
        if (count < 0) return 1;
        bad = mode_segments(count);
#endif
    } else {
        fprintf(stderr, "usage: pjtest roundtrip FILE... | pjtest seeds COUNT [LARGE] | pjtest corrupt COUNT FILE...\n"
                        "       pjtest segments COUNT   (builds with -DPJM_SEG_BYTES=..., such as pjtest-seg)\n");
        return 1;
    }
    printf("%s\n", bad ? "FAIL" : "PASS");
    return bad ? 3 : 0;
}
