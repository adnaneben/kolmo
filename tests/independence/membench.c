/* Memory and speed driver for the block-sorting stages (docs/independence/BASELINE.md parts 4-5). Apache-2.0,
   Kolmo contributors. Informal measurements: official timings go through the coordinator's queue.

   usage: build/indep-membench [--impl ref|cand] mem OP FILE SIZE THREADS
          build/indep-membench [--impl ref|cand] speed FILE SIZE THREADS [REPS]
   FILE is read and repeated or cut to SIZE bytes (SIZE 0: the whole file).
   mem: runs one stage once and prints the peak resident memory it added above the caller's own buffers (input,
        output, and for the BWT slots the n-int32 scratch the caller passes; measured with getrusage, so run one
        measurement per process). OP: bwt unbwt lzp unlzp qlfc unqlfc c18 d18.
   speed: best-of-REPS time of every stage the implementation provides, in MB/s of the stage's input, as one line
        per stage; and whether the round trip held. */
#include "indep.h"
#include "vectors_common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

static double now(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec * 1e-6; }
static double maxrss_mib(void) {
    struct rusage u; getrusage(RUSAGE_SELF, &u);
#ifdef __APPLE__
    return u.ru_maxrss / 1048576.0;
#else
    return u.ru_maxrss / 1024.0;
#endif
}
static uint8_t *load(const char *path, long size, int *n) {
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END); long fs = ftell(f); fseek(f, 0, SEEK_SET);
    if (size <= 0) size = fs;
    uint8_t *p = malloc((size_t)size + 64);
    long got = (long)fread(p, 1, (size_t)(fs < size ? fs : size), f); fclose(f);
    for (long i = got; i < size; i++) p[i] = p[i - got];
    *n = (int)size; return p;
}
static void touch(void *p, size_t n) { memset(p, 0, n); }

int main(int argc, char **argv) {
    const indep_impl *X = &indep_reference;
    int a = 1;
    if (argc > 2 && !strcmp(argv[1], "--impl")) { X = !strcmp(argv[2], "cand") ? indep_candidate() : &indep_reference; a = 3; }
    if (argc - a < 4) { fprintf(stderr, "usage: see the file header\n"); return 2; }
    const indep_bwt_params P = VEC_C18[0];
    if (!strcmp(argv[a], "mem")) {
        if (argc - a < 5) return 2;
        const char *op = argv[a + 1]; int n, th = atoi(argv[a + 4]);
        uint8_t *in = load(argv[a + 2], atol(argv[a + 3]), &n);
        size_t cap = (size_t)n + 64 + 4 * 256;
        /* the stage's input is prepared by the reference in a child process writing into shared memory, so the
           preparation's own peak never enters this process's ru_maxrss */
        uint8_t *o = mmap(NULL, cap, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0), *d = malloc((size_t)n + 64);
        int32_t *I = mmap(NULL, 4096 * 4, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
        if (o == MAP_FAILED || I == MAP_FAILED || !d) { fprintf(stderr, "out of memory\n"); return 2; }
        int *shared_sn = (int *)(I + 4000);
        int r = 1 << vec_rlog18(n, 0), sn = 0;
        int32_t *A = NULL;
        pid_t pid = fork();
        if (pid == 0) {
            int32_t *B = malloc(((size_t)n + 1) * 4); int v = 0;
            if (!strcmp(op, "unbwt")) v = indep_reference.bwt_aux(in, o, B, n, r, I, 1);
            if (!strcmp(op, "unlzp")) v = indep_reference.lzp_compress(in, o, n, 17, 96, 1);
            if (!strcmp(op, "unqlfc")) v = indep_reference.qlfc_compress(in, o, n, 2, 4 << 20, 1);
            if (!strcmp(op, "d18")) v = indep_reference.c18_compress(in, o, cap, n, &P, 1);
            *shared_sn = v; _exit(0);
        }
        waitpid(pid, NULL, 0); sn = *shared_sn;
        touch(d, (size_t)n + 64);
        if (!strcmp(op, "bwt") || !strcmp(op, "lzp") || !strcmp(op, "qlfc") || !strcmp(op, "c18")) touch(o, cap);
        else for (size_t i = 0; i < cap; i += 4096) d[0] ^= o[i];    /* fault the shared pages in */
        if (!strcmp(op, "unbwt") || !strcmp(op, "bwt")) { A = malloc(((size_t)n + 1) * 4); touch(A, ((size_t)n + 1) * 4); }
        double base = maxrss_mib();
        double t0 = now(); int rc = 0;
        if (!strcmp(op, "bwt")) rc = X->bwt_aux(in, o, A, n, r, I, th);
        else if (!strcmp(op, "unbwt")) rc = X->unbwt_aux(o, d, A, n, r, I, th);
        else if (!strcmp(op, "lzp")) rc = X->lzp_compress(in, o, n, 17, 96, th);
        else if (!strcmp(op, "unlzp")) rc = X->lzp_decompress(o, sn, d, n, 17, 96, th);
        else if (!strcmp(op, "qlfc")) rc = X->qlfc_compress(in, o, n, 2, 4 << 20, th);
        else if (!strcmp(op, "unqlfc")) rc = X->qlfc_decompress(o, sn, d, n, 2, th);
        else if (!strcmp(op, "c18")) rc = X->c18_compress(in, o, cap, n, &P, th);
        else if (!strcmp(op, "d18")) rc = X->c18_decompress(o, (size_t)sn, d, n, th);
        else { fprintf(stderr, "unknown op %s\n", op); return 2; }
        double t = now() - t0, peak = maxrss_mib();
        printf("%s n=%d T%d rc=%d base=%.1fMiB peak=%.1fMiB added=%.1fMiB (%.2f x n) time=%.3fs\n", op, n, th, rc, base, peak,
               peak - base, (peak - base) * 1048576.0 / n, t);
        return 0;
    }
    if (!strcmp(argv[a], "speed")) {
        int n, th = atoi(argv[a + 3]), reps = argc - a > 4 ? atoi(argv[a + 4]) : 3;
        uint8_t *in = load(argv[a + 1], atol(argv[a + 2]), &n);
        size_t cap = (size_t)n + 64 + 4 * 256;
        uint8_t *lz = malloc(cap), *bw = malloc(cap), *q = malloc(cap), *d = malloc(cap), *d2 = malloc(cap), *c = malloc(cap);
        int32_t *A = malloc(((size_t)n + 2) * 4), I[300];
        double best[12]; for (int k = 0; k < 12; k++) best[k] = 1e30;
        int m = 0, r = 0, qs = 0, qss = 0, cs = 0, ok = 1;
        for (int rep = 0; rep < reps; rep++) {
            double t;
#define T(k, stmt) do { t = now(); stmt; t = now() - t; if (t < best[k]) best[k] = t; } while (0)
            if (X->lzp_compress) T(0, m = X->lzp_compress(in, lz, n, 17, 96, th));
            if (m <= 0) { memcpy(lz, in, (size_t)n); m = n; }
            r = 1 << vec_rlog18(m, 0);
            if (X->bwt_aux) T(1, X->bwt_aux(lz, bw, A, m, r, I, th));
            if (X->qlfc_compress) { T(2, qs = X->qlfc_compress(bw, q, m, 2, 4 << 20, th)); T(3, qss = X->qlfc_compress(bw, c, m, 1, 4 << 20, th)); }
            if (X->qlfc_decompress && qss > 0) T(5, X->qlfc_decompress(c, qss, d, m, 1, th));
            if (X->qlfc_decompress && qs > 0) T(4, ok &= X->qlfc_decompress(q, qs, d, m, 2, th) == m && !memcmp(d, bw, (size_t)m));
            if (X->unbwt_aux) T(6, X->unbwt_aux(bw, d2, A, m, r, I, th));
            if (X->lzp_decompress && m < n) T(7, ok &= X->lzp_decompress(d2, m, d, n, 17, 96, th) == n && !memcmp(d, in, (size_t)n));
            if (X->c18_compress) T(8, cs = X->c18_compress(in, c, cap, n, &P, th));
            if (X->c18_decompress && cs > 0) T(9, ok &= X->c18_decompress(c, (size_t)cs, d, n, th) == 0 && !memcmp(d, in, (size_t)n));
#undef T
        }
        static const char *names[] = {"lzp-enc", "bwt", "qlfc-enc-adaptive", "qlfc-enc-static", "qlfc-dec-adaptive", "qlfc-dec-static",
                                      "unbwt", "lzp-dec", "c18-enc", "c18-dec"};
        const int ins[] = {n, m, m, m, m, m, m, m, n, n};
        printf("file=%s n=%d T%d lzp=%d (%.1f%%) c18=%d (%.2f%%) roundtrip=%s\n", argv[a + 1], n, th, m, 100.0 * m / n, cs, 100.0 * cs / n, ok ? "ok" : "FAILED");
        for (int k = 0; k < 10; k++) if (best[k] < 1e29) printf("  %-18s %8.1f MB/s\n", names[k], ins[k] / best[k] / 1e6);
        return ok ? 0 : 1;
    }
    return 2;
}
