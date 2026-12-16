/* SPDX-License-Identifier: Apache-2.0
 * Hostile inputs for the Phase 4B transform and its P4B1 frames.
 *
 * The conformance tool mutates codec streams only. This candidate supplies
 * a transform, so that pass has nothing to mutate. Here every mutated
 * (column, samples) tuple that b4_inverse accepts must be canonical: its
 * output must transform back to exactly that tuple. Every mutated frame
 * must be refused or restore the original bytes. Buffers are exact-size
 * heap blocks so a sanitizer build traps any overrun. Checks never sit
 * inside assert(). Exit status 2 on any failure. */
#include "frame.h"
#include "indep.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NEED(x) do { if (!(x)) { fprintf(stderr, "hostile.c/%d failed %s\n", __LINE__, #x); exit(2); } } while (0)

static uint64_t seed = 20261216;
static unsigned long tuples, tuples_accepted, tuples_wrong, frames, frames_accepted, frames_wrong, failures;

static uint64_t rnd(uint64_t m) { return m ? indep_splitmix(&seed) % m : 0; }

static void fail(const char *what, const char *spec, unsigned k) {
    fprintf(stderr, "hostile failure: %s on %s, mutation %u\n", what, spec, k);
    failures++;
}

static uint8_t *input(char *spec, size_t size, int *n, int limit) {
    static const char *kinds[] = {"text", "binary", "runs", "skew", "period", "random", "zero", "lzp", "alpha"};
    int len = 1 + (int)(rnd(4) ? rnd(4096) : rnd((uint64_t)limit));
    snprintf(spec, size, "%s:%d:%u", kinds[rnd(9)], len, (unsigned)rnd(64));
    uint8_t *x = indep_make_input(spec, n);
    NEED(x && *n == len);
    return x;
}

/* One sample per block or several, as P4B1 and the wider inverse use. */
static int pick_step(int n) {
    if (rnd(2)) {
        int s = 2;
        while (s < n) s <<= 1;
        return s;
    }
    return 1 << (1 + rnd(14));
}

static void transform_case(unsigned rounds) {
    char spec[64];
    int n;
    uint8_t *x = input(spec, sizeof spec, &n, 200000);
    int step = pick_step(n), count = 1 + (n - 1) / step;
    int32_t *a = malloc(4 * ((size_t)n + 1)), *rows = malloc(4 * (size_t)count);
    int32_t *mrows = malloc(4 * (size_t)count), *again = malloc(4 * (size_t)count);
    uint8_t *col = malloc((size_t)n), *mcol = malloc((size_t)n), *out = malloc((size_t)n), *back = malloc((size_t)n);
    NEED(a && rows && mrows && again && col && mcol && out && back);
    NEED(!b4_forward(x, col, a, n, step, rows, 1));
    NEED(!b4_inverse(col, out, a, n, step, rows, 1) && !memcmp(out, x, (size_t)n));
    for (unsigned k = 0; k < rounds; k++) {
        memcpy(mcol, col, (size_t)n);
        memcpy(mrows, rows, 4 * (size_t)count);
        unsigned kind = (unsigned)rnd(6);
        if (kind == 0 || kind == 5) {
            for (unsigned f = 1 + (unsigned)rnd(3); f--;) mcol[rnd((uint64_t)n)] ^= (uint8_t)(1 + rnd(255));
        }
        if (kind == 1 || kind == 5) mrows[rnd((uint64_t)count)] = 1 + (int32_t)rnd((uint64_t)n);
        if (kind == 2) mrows[0] = 1 + (int32_t)rnd((uint64_t)n);
        if (kind == 3) {
            size_t i = rnd((uint64_t)n), j = rnd((uint64_t)n);
            uint8_t t = mcol[i]; mcol[i] = mcol[j]; mcol[j] = t;
        }
        if (kind == 4) {
            if (count > 1) mrows[1 + rnd((uint64_t)count - 1)] = mrows[0];
            else mrows[0] = 1 + (int32_t)rnd((uint64_t)n);
        }
        if (!memcmp(mcol, col, (size_t)n) && !memcmp(mrows, rows, 4 * (size_t)count)) continue;
        tuples++;
        int threads = 1 + (int)rnd(4), alias = (int)rnd(2), rc;
        if (alias) {
            memcpy(out, mcol, (size_t)n);
            rc = b4_inverse(out, out, a, n, step, mrows, threads);
        } else {
            rc = b4_inverse(mcol, out, a, n, step, mrows, threads);
        }
        if (rc != 0 && rc != -1) { fail("transform return code", spec, k); continue; }
        if (rc) continue;
        tuples_accepted++;
        /* Accepted: the tuple must be the one this output produces. */
        if (b4_forward(out, back, a, n, step, again, 1) || memcmp(back, mcol, (size_t)n) ||
            memcmp(again, mrows, 4 * (size_t)count)) {
            tuples_wrong++;
            fail("non-canonical transform tuple accepted", spec, k);
        }
    }
    free(a); free(rows); free(mrows); free(again); free(col); free(mcol); free(out); free(back); free(x);
}

static void frame_case(unsigned rounds) {
    char spec[64];
    int n;
    uint8_t *x = input(spec, sizeof spec, &n, 600000);
    int policy = (int)rnd(6);
    size_t b = b4_bound((size_t)n), z;
    uint8_t *f = malloc(b), *m = malloc(b + 64);
    NEED(f && m);
    z = b4_pack(x, (size_t)n, f, b, policy, 1);
    NEED(z && z <= b);
    for (unsigned k = 0; k < rounds; k++) {
        size_t mz = z, want = (size_t)n;
        memcpy(m, f, z);
        unsigned kind = (unsigned)rnd(5);
        if (kind == 0) {
            for (unsigned c = 1 + (unsigned)rnd(3); c--;) m[rnd(z)] ^= (uint8_t)(1 + rnd(255));
        } else if (kind == 1) {
            mz = (size_t)rnd(z);
        } else if (kind == 2) {
            size_t extra = 1 + (size_t)rnd(32);
            for (size_t i = 0; i < extra; i++) m[z + i] = (uint8_t)rnd(256);
            mz = z + extra;
            if (rnd(2)) m[rnd(z)] ^= 0x80;
        } else if (kind == 3) {
            /* Header and block directory. */
            size_t head = z < 64 ? z : 64;
            m[rnd(head)] = (uint8_t)rnd(256);
        } else {
            want = rnd(2) ? (size_t)n + 1 : (n ? (size_t)n - 1 : 1);
        }
        if (mz == z && want == (size_t)n && !memcmp(m, f, z)) continue;
        frames++;
        uint8_t *d = malloc(want ? want : 1), *frame = malloc(mz ? mz : 1);
        NEED(d && frame);
        memcpy(frame, m, mz);
        int rc = b4_unpack(frame, mz, d, want, 1 + (int)rnd(4));
        if (rc != 0 && rc != -1) fail("frame return code", spec, k);
        else if (!rc) {
            frames_accepted++;
            if (want != (size_t)n || memcmp(d, x, want)) {
                frames_wrong++;
                fail("mutated frame decoded to other bytes", spec, k);
            }
        }
        free(d); free(frame);
    }
    free(f); free(m); free(x);
}

int main(int argc, char **argv) {
    unsigned inputs = argc > 1 ? (unsigned)atoi(argv[1]) : 300, rounds = argc > 2 ? (unsigned)atoi(argv[2]) : 40;
    if (argc > 3) seed = strtoull(argv[3], NULL, 10);
    NEED(inputs && rounds);
    for (unsigned i = 0; i < inputs; i++) {
        transform_case(rounds);
        frame_case(rounds);
    }
    printf("transform: %lu mutated tuples, %lu accepted, %lu of them non-canonical\n",
           tuples, tuples_accepted, tuples_wrong);
    printf("P4B1: %lu mutated frames, %lu accepted, %lu of them with other bytes\n",
           frames, frames_accepted, frames_wrong);
    printf("hostile: %lu mutated streams, %lu failures\n", tuples + frames, failures);
    return failures || !(tuples + frames) ? 1 : 0;
}
