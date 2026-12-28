/* SPDX-License-Identifier: Apache-2.0
 *
 * pjcyc.c: cycles and instructions of the PJM model stage alone, per block-sorted string (development proxy).
 *
 * WHAT: for each FILE (a block-sorted string as mkbwt.sh writes it) runs pjm_enc_ws() and pjm_dec_t() REPS times
 *       each, checks the round trip, and prints
 *           name  n  bytes_out  enc_cyc/B  enc_instr/B  dec_cyc/B  dec_instr/B  enc_MB/s  dec_MB/s
 *       The cycle and instruction columns are the MINIMUM over the repetitions of the kernel's per-process counters
 *       (proc_pid_rusage, RUSAGE_INFO_V4: ri_cycles, ri_instructions) read around the call alone; the minimum is the
 *       run least disturbed by other work on the machine. They are development proxies (BRIEF rule 4), not timings.
 *       -t T passes T threads to the segment coders (pjm_enc_t / pjm_dec_t); cycles are then summed over threads.
 *       The MB/s columns are input bytes per wall-clock second of the fastest repetition (the only columns that
 *       show what threads gain; they move with machine load even more than cycles do).
 * WHO:  Claude, 2026-12-17, lane G of the native codec performance programme. New file.
 *
 * Usage: pjcyc [-p lite|mix|fast|strong|auto] [-r REPS] [-t THREADS] FILE...
 * Exit status: 0 when every round trip matched, 3 otherwise.
 */
#include "pjm.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static double now_s(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}

/* -DPJCYC_OLD: build against a pjm.c without the threaded entry points (lane F's, for before/after runs) */
#ifdef PJCYC_OLD
#define pjm_enc_t(x, n, y, cap, p, ws, err, t) pjm_enc_ws(x, n, y, cap, p, ws, err)
#define pjm_dec_t(y, z, b, n, t) pjm_dec(y, z, b, n)
#endif

#if defined(__APPLE__)
#include <libproc.h>
#include <unistd.h>
static void counters(uint64_t *ins, uint64_t *cyc) {
    struct rusage_info_v4 ri;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri)) { *ins = *cyc = 0; return; }
    *ins = ri.ri_instructions;
    *cyc = ri.ri_cycles;
}
#else
static void counters(uint64_t *ins, uint64_t *cyc) { *ins = *cyc = 0; }
#endif

int main(int argc, char **argv) {
    int preset = PJM_MIX, reps = 3, threads = 1, arg = 1;
    static const char *const names[5] = {"lite", "mix", "fast", "strong", "auto"};
    for (; arg < argc && argv[arg][0] == '-'; arg++) {
        if (!strcmp(argv[arg], "-p") && arg + 1 < argc) {
            int found = -1;
            arg++;
            for (int k = 0; k < 5; k++) if (!strcmp(argv[arg], names[k])) found = k;
            if (found < 0) { fprintf(stderr, "pjcyc: unknown preset %s\n", argv[arg]); return 1; }
            preset = found;
        } else if (!strcmp(argv[arg], "-r") && arg + 1 < argc) reps = atoi(argv[++arg]);
        else if (!strcmp(argv[arg], "-t") && arg + 1 < argc) threads = atoi(argv[++arg]);
        else { fprintf(stderr, "usage: pjcyc [-p PRESET] [-r REPS] [-t THREADS] FILE...\n"); return 1; }
    }
    if (reps < 1 || threads < 1 || threads > 16) { fprintf(stderr, "pjcyc: bad -r or -t\n"); return 1; }
    int status = 0;
    double tn = 0, tz = 0, tec = 0, tei = 0, tdc = 0, tdi = 0, tew = 0, tdw = 0;
    for (; arg < argc; arg++) {
        FILE *f = fopen(argv[arg], "rb");
        if (!f) { perror(argv[arg]); return 2; }
        fseek(f, 0, SEEK_END);
        size_t n = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        size_t cap = pjm_bound(n);
        uint8_t *x = malloc(n + 1), *y = malloc(cap), *back = malloc(n + 1);
        void *ws = malloc(pjm_state_bytes());
        if (!x || !y || !back || !ws || fread(x, 1, n, f) != n) {
            fprintf(stderr, "pjcyc: read/alloc failed\n");
            return 2;
        }
        fclose(f);
        uint64_t ec = UINT64_MAX, ei = UINT64_MAX, dc = UINT64_MAX, di = UINT64_MAX;
        double ew = 1e30, dw = 1e30;
        size_t z = 0;
        int bad = 0;
        for (int r = 0; r < reps; r++) {
            uint64_t i0, c0, i1, c1, i2, c2;
            int err = 0;
            const double w0 = now_s();
            counters(&i0, &c0);
            z = pjm_enc_t(x, n, y, cap, preset, ws, &err, threads);
            counters(&i1, &c1);
            const double w1 = now_s();
            int rc = z ? pjm_dec_t(y, z, back, n, threads) : -1;
            counters(&i2, &c2);
            const double w2 = now_s();
            if (w1 - w0 < ew) ew = w1 - w0;
            if (w2 - w1 < dw) dw = w2 - w1;
            if (rc || memcmp(x, back, n)) bad = 1;
            if (c1 - c0 < ec) ec = c1 - c0;
            if (i1 - i0 < ei) ei = i1 - i0;
            if (c2 - c1 < dc) dc = c2 - c1;
            if (i2 - i1 < di) di = i2 - i1;
        }
        const char *name = strrchr(argv[arg], '/');
        double dn = n ? (double)n : 1.0;
        printf("%s\t%zu\t%zu\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f%s\n", name ? name + 1 : argv[arg], n, z, ec / dn,
               ei / dn, dc / dn, di / dn, dn / ew / 1e6, dn / dw / 1e6, bad ? "\tROUNDTRIP-FAILED" : "");
        tn += (double)n; tz += (double)z; tec += (double)ec; tei += (double)ei; tdc += (double)dc; tdi += (double)di;
        tew += ew; tdw += dw;
        if (bad) status = 3;
        free(x); free(y); free(back); free(ws);
    }
    if (tn > 0)
        printf("TOTAL\t%.0f\t%.0f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\n", tn, tz, tec / tn, tei / tn, tdc / tn,
               tdi / tn, tn / tew / 1e6, tn / tdw / 1e6);
    return status;
}
