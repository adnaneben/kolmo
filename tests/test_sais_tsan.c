/* Suffix sorting under ThreadSanitizer (make check-tsan): kolmo_sais_bwt_aux and kolmo_sais_unbwt_aux on the crew of
   src/algo/par.c at 2 to 16 threads must give the one-thread BWT and indexes and invert exactly, with no TSan report
   other than the two benign ones that tests/tsan.supp names (see the reasoning there). The inputs are text-like and
   repetitive so that the LMS substrings are not all distinct: that takes libsais into the recursion and then into the
   multithreaded gather_lms_suffixes_8u, the region whose speculative overlap TSan reports. Also built without TSan
   (make build/test-sais-threads) for a quick determinism run at many repetitions: test-sais-threads REPS. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "algo/sais/sais.h"

static uint8_t *gen(int kind, int n) {
    uint8_t *in = malloc((size_t)n); uint64_t x = 88172645463325252ull + (uint64_t)kind;
    static const char *words[] = {"the ", "block ", "sorting ", "kolmo ", "data ", "\n", "run ", "of ", "a ", "1234 "};
    int w = 0, wp = 0;
    for (int i = 0; i < n; i++) {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        switch (kind) {
            case 0:                                                        /* words with long repeats */
                if (!words[w][wp]) { w = (int)(x % 10); wp = 0; if ((x >> 20) % 50 == 0 && i > 5000) { int L = 200 + (int)(x >> 40) % 300, s = i - 4000; for (int k = 0; k < L && i < n; k++) in[i++] = in[s + k]; i--; continue; } }
                in[i] = (uint8_t)words[w][wp++]; break;
            case 1: in[i] = (uint8_t)"ACGT"[x & 3]; break;                 /* small alphabet */
            default: in[i] = i < n / 2 ? (uint8_t)('a' + x % 26) : in[i - n / 2]; break;   /* a half repeated */
        }
    }
    return in;
}

int main(int argc, char **argv) {
    static const int THREADS[] = {2, 3, 4, 5, 8, 16};
    int reps = argc > 1 ? atoi(argv[1]) : 1, fails = 0, runs = 0;
    const int n = 1 << 20, r = 1 << 14, ni = (n - 1) / r + 1;
    uint8_t *U0 = malloc((size_t)n), *U = malloc((size_t)n), *D = malloc((size_t)n);
    int32_t *A = malloc(((size_t)n + 1) * sizeof(int32_t)), *I0 = malloc((size_t)ni * sizeof(int32_t)), *I = malloc((size_t)ni * sizeof(int32_t));
    for (int kind = 0; kind < 3; kind++) {
        uint8_t *T = gen(kind, n);
        if (kolmo_sais_bwt_aux(T, U0, A, n, r, I0, 1)) { printf("FAIL: kind %d: one-thread BWT failed\n", kind); fails++; free(T); continue; }
        for (int rep = 0; rep < reps; rep++)
            for (size_t k = 0; k < sizeof(THREADS) / sizeof(THREADS[0]); k++) {
                int t = THREADS[k]; runs++;
                memset(A, 0x5a, (size_t)n * sizeof(int32_t));
                if (kolmo_sais_bwt_aux(T, U, A, n, r, I, t) || memcmp(U, U0, (size_t)n) || memcmp(I, I0, (size_t)ni * sizeof(int32_t))) {
                    printf("FAIL: kind %d, %d threads, repetition %d: BWT or indexes differ from one thread\n", kind, t, rep); fails++; continue;
                }
                if (rep == 0 && (kolmo_sais_unbwt_aux(U, D, A, n, r, I, t) || memcmp(D, T, (size_t)n))) {
                    printf("FAIL: kind %d, %d threads: inverse BWT\n", kind, t); fails++;
                }
            }
        free(T);
    }
    printf("test-sais-tsan: %d multithreaded runs, %s\n", runs, fails ? "FAILED" : "identical to one thread");
    free(U0); free(U); free(D); free(A); free(I0); free(I);
    return fails != 0;
}
