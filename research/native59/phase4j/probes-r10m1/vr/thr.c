/* SPDX-License-Identifier: Apache-2.0
 *
 * thr.c: verify:R10-review's concurrency test of lane SC's per-thread pointers (CLAUDE 2026-12-27
 * (verify:R10-review), new file, test only, not Codex code). Linked with claude/p4j-r10's frame.c; built with TSan and
 * with ASan+UBSan by verify.sh.
 *
 * Suspicion: sc_enc / sc_dec are _Thread_local pointers to the caller's ScCrc, set for the duration of one
 * b4_pack_crc() / b4_unpack_crc() call. If two application threads call the wrappers at once (or one calls the
 * wrapper while another calls plain b4_pack() / b4_unpack()), a shared pointer would mix their CRCs or make a plain
 * caller's check statement write into another thread's ScCrc. The codec's own worker threads (kolmo_par_for, the CRC
 * thread of pack_j()) must never see the pointer and must not race with the statement that reads the CRC thread's raw.
 *
 * NTH application threads (default 6) each run ROUNDS rounds; per round a thread picks a length (both sides of 64 KiB
 * and of 1 MiB, where pack_j() starts its CRC thread at 3+ inner threads), a content kind, a policy 0-12 and an inner
 * thread count 1-4, and calls, alternately, either the wrappers (b4_pack_crc + b4_unpack_crc with or without a
 * release callback) or the plain entry points (b4_pack + b4_unpack). Checks: frames equal across both entry points (a
 * per-thread recomputation), every CRC equals a bitwise oracle continued from the thread's running value, decoded
 * bytes equal the input, refusal of a CRC-damaged frame leaves *crc unchanged.
 *   thr [NTH] [ROUNDS]
 */
#include "frame.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>

/* CLAUDE 2026-12-27 (verify:R10-review): proof that pack_j()'s CRC thread really ran (crc_par). verify.sh compiles
 * frame.c with -Dpthread_create=thr_pthread_create; a call whose argument is a CrcRun for the input this thread is
 * packing ({pthread_t th; const uint8_t *src; size_t n; ...}, frame.c) is counted as a CRC thread. */
static _Thread_local const uint8_t *cur_x;
static _Thread_local size_t cur_n;
static atomic_long crc_threads;
int thr_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*f)(void *), void *arg);
int thr_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*f)(void *), void *arg) {
    struct { pthread_t th; const uint8_t *src; size_t n; } *c = arg;
    if (cur_x && c->src == cur_x && c->n == cur_n) atomic_fetch_add(&crc_threads, 1);
    return pthread_create(t, a, f, arg);
}

static uint32_t oracle(uint32_t crc, const uint8_t *p, size_t n) {
    uint32_t c = ~crc;
    for (; n; p++, n--) { c ^= *p; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0x82f63b78u & (0u - (c & 1))); }
    return ~c;
}
typedef struct { int id, rounds; long cases, fails; } Arg;
static uint64_t step(uint64_t *s) { *s ^= *s << 13; *s ^= *s >> 7; *s ^= *s << 17; return *s; }
static void rel_cb(void *ctx) { (*(int *)ctx)++; }
/* 1 MiB + 1: in the -DP4J_TEST_SCALE build (256 KiB blocks) 5 blocks, so 6 inner threads start the CRC thread; in the
 * normal build one block (no CRC thread below 32 MiB) */
static const size_t sizes[] = {0, 70, 65535, 65536, 65600, 300000, (1u << 20), (1u << 20) + 1, (1u << 20) + 333};

static void *run(void *p) {
    Arg *a = p;
    uint64_t s = 0x9e3779b97f4a7c15ull * (uint64_t)(a->id + 1);
    uint32_t run_crc = (uint32_t)step(&s);
    for (int r = 0; r < a->rounds; r++) {
        size_t n = sizes[step(&s) % (sizeof sizes / sizeof sizes[0])];
        int policy = (int)(step(&s) % 13), inner = 1 + (int)(step(&s) % 6), wrap = (int)((r + a->id) & 1);
        uint8_t *x = malloc(n ? n : 1), *o = malloc(n ? n : 1);
        int kind = (int)(step(&s) % 3);
        for (size_t i = 0; i < n; i++) x[i] = kind == 0 ? (uint8_t)step(&s) : kind == 1 ? (uint8_t)("abcab\n"[i % 6] + (i % 997 == 0)) : (uint8_t)(i >> 12);
        size_t cap = b4_bound(n);
        uint8_t *y = malloc(cap ? cap : 1), *y0 = malloc(cap ? cap : 1);
        a->cases++;
        cur_x = NULL;
        size_t z0 = b4_pack(x, n, y0, cap, policy, inner);
        if (wrap) {
            uint32_t c = run_crc;
            cur_x = x; cur_n = n;
            size_t z = b4_pack_crc(x, n, y, cap, policy, inner, &c);
            if (z != z0 || (z && memcmp(y, y0, z))) { a->fails++; printf("FAIL t%d r%d: frame differs\n", a->id, r); }
            if (z && c != oracle(run_crc, x, n)) { a->fails++; printf("FAIL t%d r%d n=%zu p=%d i=%d: enc crc\n", a->id, r, n, policy, inner); }
            if (z) {
                int calls = 0;
                uint32_t d = run_crc;
                int rc = b4_unpack_crc(y, z, o, n, inner, SIZE_MAX, (r & 2) ? rel_cb : NULL, &calls, &d);
                if (rc || (n && memcmp(o, x, n)) || d != c || calls > 1) { a->fails++; printf("FAIL t%d r%d n=%zu p=%d i=%d: dec rc %d crc %08x/%08x\n", a->id, r, n, policy, inner, rc, d, c); }
                if (z >= 16) {
                    y[13] ^= 0x10;
                    uint32_t e = 0xdeadbeefu;
                    if (!b4_unpack_crc(y, z, o, n, inner, SIZE_MAX, NULL, NULL, &e) || e != 0xdeadbeefu) { a->fails++; printf("FAIL t%d r%d: damaged CRC word\n", a->id, r); }
                }
                run_crc = c;
            }
        } else {
            if (z0 && (b4_unpack(y0, z0, o, n, inner) || (n && memcmp(o, x, n)))) { a->fails++; printf("FAIL t%d r%d: plain decode\n", a->id, r); }
        }
        free(x); free(o); free(y); free(y0);
    }
    return NULL;
}

int main(int argc, char **argv) {
    int nth = argc > 1 ? atoi(argv[1]) : 6, rounds = argc > 2 ? atoi(argv[2]) : 24;
    pthread_t th[32];
    Arg a[32];
    if (nth > 32) nth = 32;
    for (int i = 0; i < nth; i++) { a[i] = (Arg){i, rounds, 0, 0}; pthread_create(&th[i], NULL, run, &a[i]); }
    long cases = 0, fails = 0;
    for (int i = 0; i < nth; i++) { pthread_join(th[i], NULL); cases += a[i].cases; fails += a[i].fails; }
    printf("THR %s threads=%d cases=%ld fails=%ld crc_threads_in_wrapped_calls=%ld\n", fails ? "FAIL" : "PASS", nth, cases,
           fails, (long)atomic_load(&crc_threads));
    return fails ? 1 : 0;
}
