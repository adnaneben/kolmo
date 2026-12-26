/* SPDX-License-Identifier: Apache-2.0
 *
 * elcyc.c: cycles and instructions of the PJM model ENCODER alone, per block-sorted string (development proxy).
 *
 * WHAT: model/pjcyc.c without the decode: for each FILE (a block-sorted string as model/mkbwt.sh writes it) runs
 *       pjm_enc_t() REPS times and prints, in pjcyc's column order (so probes-d2/cycab.py and probes-el/elab.py read
 *       it),
 *           name  n  bytes_out  enc_cyc/B  enc_instr/B  0  0  enc_MB/s  0
 *       The cycle and instruction columns are the MINIMUM over the repetitions of the kernel's per-process counters
 *       (proc_pid_rusage, RUSAGE_INFO_V4) read around the call alone. -v also decodes once (pjm_dec_t, not counted)
 *       and fails on a mismatch; -o DIR writes each stream to DIR/name.pjm (to compare two builds' bytes with cmp).
 *       Without -v nothing is decoded, so the "take-out" builds of probes-el/takeout.sh (which code wrong bytes on
 *       purpose) can be timed. Development proxy (BRIEF rule 4), not timing.
 * WHO:  Claude, 2026-12-26, lane EL (round 8). New file (a cut-down copy of lane G's pjcyc.c).
 *
 * Usage: elcyc [-p lite|mix|fast|strong|auto] [-r REPS] [-t THREADS] [-v] [-o DIR] FILE...
 * Exit status: 0, or 3 when a -v round trip failed.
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
    int preset = PJM_MIX, reps = 3, threads = 1, verify = 0, arg = 1;
    const char *odir = NULL;
    static const char *const names[5] = {"lite", "mix", "fast", "strong", "auto"};
    for (; arg < argc && argv[arg][0] == '-'; arg++) {
        if (!strcmp(argv[arg], "-p") && arg + 1 < argc) {
            int found = -1;
            arg++;
            for (int k = 0; k < 5; k++) if (!strcmp(argv[arg], names[k])) found = k;
            if (found < 0) { fprintf(stderr, "elcyc: unknown preset %s\n", argv[arg]); return 1; }
            preset = found;
        } else if (!strcmp(argv[arg], "-r") && arg + 1 < argc) reps = atoi(argv[++arg]);
        else if (!strcmp(argv[arg], "-t") && arg + 1 < argc) threads = atoi(argv[++arg]);
        else if (!strcmp(argv[arg], "-v")) verify = 1;
        else if (!strcmp(argv[arg], "-o") && arg + 1 < argc) odir = argv[++arg];
        else { fprintf(stderr, "usage: elcyc [-p PRESET] [-r REPS] [-t THREADS] [-v] [-o DIR] FILE...\n"); return 1; }
    }
    if (reps < 1 || threads < 1 || threads > 16) { fprintf(stderr, "elcyc: bad -r or -t\n"); return 1; }
    int status = 0;
    double tn = 0, tz = 0, tec = 0, tei = 0, tew = 0;
    for (; arg < argc; arg++) {
        FILE *f = fopen(argv[arg], "rb");
        if (!f) { perror(argv[arg]); return 2; }
        fseek(f, 0, SEEK_END);
        size_t n = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        size_t cap = pjm_bound(n);
        uint8_t *x = malloc(n + 1), *y = malloc(cap), *back = malloc(n + 1);
        void *ws = malloc(pjm_state_bytes());
        if (!x || !y || !back || !ws || fread(x, 1, n, f) != n) { fprintf(stderr, "elcyc: read/alloc failed\n"); return 2; }
        fclose(f);
        uint64_t ec = UINT64_MAX, ei = UINT64_MAX;
        double ew = 1e30;
        size_t z = 0;
        for (int r = 0; r < reps; r++) {
            uint64_t i0, c0, i1, c1;
            int err = 0;
            const double w0 = now_s();
            counters(&i0, &c0);
            z = pjm_enc_t(x, n, y, cap, preset, ws, &err, threads);
            counters(&i1, &c1);
            const double w1 = now_s();
            if (w1 - w0 < ew) ew = w1 - w0;
            if (c1 - c0 < ec) ec = c1 - c0;
            if (i1 - i0 < ei) ei = i1 - i0;
        }
        int bad = 0;
        if (verify) bad = !z || pjm_dec_t(y, z, back, n, 1) || memcmp(x, back, n);
        const char *name = strrchr(argv[arg], '/');
        name = name ? name + 1 : argv[arg];
        if (odir) {
            char path[4096];
            snprintf(path, sizeof path, "%s/%s.pjm", odir, name);
            FILE *o = fopen(path, "wb");
            if (!o || fwrite(y, 1, z, o) != z || fclose(o)) { fprintf(stderr, "elcyc: cannot write %s\n", path); return 2; }
        }
        double dn = n ? (double)n : 1.0;
        printf("%s\t%zu\t%zu\t%.2f\t%.2f\t0\t0\t%.1f\t0%s\n", name, n, z, ec / dn, ei / dn, dn / ew / 1e6,
               bad ? "\tROUNDTRIP-FAILED" : "");
        tn += (double)n; tz += (double)z; tec += (double)ec; tei += (double)ei; tew += ew;
        if (bad) status = 3;
        free(x); free(y); free(back); free(ws);
    }
    if (tn > 0)
        printf("TOTAL\t%.0f\t%.0f\t%.3f\t%.3f\t0\t0\t%.1f\t0\n", tn, tz, tec / tn, tei / tn, tn / tew / 1e6);
    return status;
}
