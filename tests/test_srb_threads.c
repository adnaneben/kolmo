/* First use of the bzip2 rebuild from many threads at once (review of PR #128, R1). Each of NPROC fresh processes
 * starts NTHR threads that wait at a barrier and then decode, analyse and re-encode the same bzip2 stream, and run the
 * whole route (srb_forward, srb_inverse) on it. Nothing in kbz2 may be filled in lazily on first use: a fresh process
 * per round makes every round a first use. Run under TSan (make check-srb-threads-tsan) to see a race, if there is one.
 * Usage: test-srb-threads FILE  (FILE: fuzz/corpus/srb/fwd_s.bz2; its first byte is the fuzz selector and is skipped) */
#include "algo/kbz2.h"
#include "algo/srb.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define NPROC 24
#define NTHR 16

static const uint8_t *g_in; static size_t g_n;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv = PTHREAD_COND_INITIALIZER;
static int g_waiting, g_go;   /* a barrier: macOS has no pthread_barrier_t */

static void *worker(void *arg) {
    int t = (int)(intptr_t)arg, bad = 0;
    pthread_mutex_lock(&g_mu);
    if (++g_waiting == NTHR) { g_go = 1; pthread_cond_broadcast(&g_cv); }
    while (!g_go) pthread_cond_wait(&g_cv, &g_mu);
    pthread_mutex_unlock(&g_mu);
    uint8_t *raw = NULL, *re = NULL; size_t rawn = 0, ren = 0, used = 0;
    if (t & 1) {   /* half the threads start with the encoder side, half with the decoder */
        uint32_t *ptrs = NULL, nb = 0;
        if (kbz2_decode(g_in, g_n, 64u << 20, &raw, &rawn, &used, &ptrs, &nb) != 0) bad = 1;
        free(raw); free(ptrs); raw = NULL;
    }
    kbz2_params p;
    if (kbz2_analyse(g_in, g_n, 64u << 20, &raw, &rawn, &used, &p, NULL) != 0) return (void *)1;
    if (kbz2_encode(raw, rawn, &p, &re, &ren) != 0 || ren != used || memcmp(re, g_in, used)) bad = 1;
    free(raw); free(re); kbz2_params_free(&p);
    srb_opts op = {0, 0, 0, 0, 0};
    uint8_t *fw = NULL, *back = NULL; size_t fwn = 0, backn = 0;
    int fr = srb_forward(g_in, g_n, &op, &fw, &fwn, NULL);
    if (fr == 0) {
        if (srb_inverse(fw, fwn, g_n, &back, &backn) != 0 || backn != g_n || memcmp(back, g_in, g_n)) bad = 1;
        free(fw); free(back);
    } else if (fr < 0) bad = 1;
    return (void *)(intptr_t)bad;
}

static int one_process(void) {
    pthread_t th[NTHR]; int bad = 0;
    for (int i = 0; i < NTHR; i++)
        if (pthread_create(&th[i], NULL, worker, (void *)(intptr_t)i)) return 1;
    for (int i = 0; i < NTHR; i++) { void *r; pthread_join(th[i], &r); bad |= r != NULL; }
    return bad;
}

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s FILE\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 2; }
    static uint8_t buf[1 << 20]; size_t n = fread(buf, 1, sizeof buf, f); fclose(f);
    if (n < 2) { fprintf(stderr, "%s: too short\n", argv[1]); return 2; }
    g_in = buf + 1; g_n = n - 1;   /* the first byte is the fuzz selector */
    int fails = 0;
    for (int p = 0; p < NPROC; p++) {
        pid_t pid = fork();
        if (pid < 0) { perror("fork"); return 2; }
        if (pid == 0) _exit(one_process());
        int st; waitpid(pid, &st, 0);
        if (!WIFEXITED(st) || WEXITSTATUS(st)) { fprintf(stderr, "process %d failed (status %d)\n", p, st); fails++; }
    }
    if (fails) { fprintf(stderr, "test-srb-threads: %d of %d processes failed\n", fails, NPROC); return 1; }
    printf("test-srb-threads: %d processes x %d threads, first-use decode/encode: ok\n", NPROC, NTHR);
    return 0;
}
