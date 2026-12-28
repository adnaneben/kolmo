/* SPDX-License-Identifier: Apache-2.0
 *
 * sc0.c: lane SC step 0 (CLAUDE 2026-12-27 (lane SC), new file, not Codex code). What the shell's second CRC pass
 * costs, in process, one thread. For each FILE it reads the bytes into a fresh buffer, then REPS times, each time
 * after streaming through a 96 MiB eviction buffer (so the file's bytes are not cache-resident: "cold"), runs
 *     kw      the shell's CRC (kwrap_p4j.h kw_crc32c(): one dependent chain of the 8-byte CRC instruction)
 *     p4j     crc.h p4j_crc32c() (three streams, Gopal et al. 2011), the frame's pass
 *     raw     crc.h p4j_crc_raw() (the same three streams, raw register)
 * and, warm, the combination steps alone (crc.h p4j_crc32c_cat(), x8nmodp at the file's length and at 128 MiB).
 * Prints the minimum per-process cycles and instructions per byte of each arm (kernel counters, proc_pid_rusage, as
 * model/pjcyc.c) and the microseconds per combination, and checks that every arm gives the same CRC-32C.
 * Development proxy only, not timing evidence.
 * Build: cc -O3 -mcpu=native -ffp-contract=off -I.. -I../../../../src sc0.c ../../../../src/arch/crc32c.c ... (sc0.sh)
 * Usage: sc0 [-r REPS] FILE...
 */
#include "crc.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <libproc.h>
#include <unistd.h>
#include <pthread.h>
#include "arch/x86_64/crc32c_sse42.c" /* kolmo_crc32c(), as frame.c includes it */
#include "arch/aarch64/crc32c_arm.c"
#include "arch/crc32c.c"

static void counters(uint64_t *ins, uint64_t *cyc) {
    struct rusage_info_v4 ri;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ri)) { *ins = *cyc = 0; return; }
    *ins = ri.ri_instructions;
    *cyc = ri.ri_cycles;
}
/* kwrap_p4j.h's kw_crc32c(), arm64 branch, copied (kwrap_p4j.h holds main()) */
static __attribute__((noinline)) uint32_t kw_crc32c(const uint8_t *p, size_t n) {
    uint32_t c = 0xffffffffu;
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; memcpy(&v, p, 8); c = __crc32cd(c, v); }
    for (; n; p++, n--) c = __crc32cb(c, *p);
    return ~c;
}
static __attribute__((noinline)) uint32_t a_p4j(const uint8_t *p, size_t n) { return p4j_crc32c(0, p, n); }
static __attribute__((noinline)) uint32_t a_raw(const uint8_t *p, size_t n) { return p4j_crc_raw(p, n); }
static volatile uint64_t sink;
static void evict(uint8_t *e, size_t m) { uint64_t s = 0; for (size_t i = 0; i < m; i += 64) { e[i]++; s += e[i]; } sink += s; }
static double now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC_RAW, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }

int main(int argc, char **argv) {
    int reps = 7, arg = 1;
    if (arg + 1 < argc && !strcmp(argv[arg], "-r")) { reps = atoi(argv[arg + 1]); arg += 2; }
    size_t em = (size_t)96 << 20;
    uint8_t *e = malloc(em);
    if (!e) return 2;
    memset(e, 1, em);
    int bad = 0;
    for (; arg < argc; arg++) {
        FILE *f = fopen(argv[arg], "rb");
        if (!f) return 2;
        fseek(f, 0, SEEK_END);
        size_t n = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *x = malloc(n + 1);
        if (!x || fread(x, 1, n, f) != n) return 2;
        fclose(f);
        double best_c[3] = {1e30, 1e30, 1e30}, best_i[3] = {1e30, 1e30, 1e30};
        uint32_t val[3] = {0};
        for (int r = 0; r < reps; r++)
            for (int a = 0; a < 3; a++) {
                int k = (a + r) % 3; /* rotating order */
                evict(e, em);
                uint64_t i0, c0, i1, c1;
                counters(&i0, &c0);
                uint32_t v = k == 0 ? kw_crc32c(x, n) : k == 1 ? a_p4j(x, n) : a_raw(x, n);
                counters(&i1, &c1);
                double cy = (double)(c1 - c0), in = (double)(i1 - i0);
                if (k == 2) v = p4j_crc32c_cat(0, v, n); /* raw -> CRC-32C of x, outside the window */
                val[k] = v;
                if (cy / n < best_c[k]) best_c[k] = cy / n;
                if (in / n < best_i[k]) best_i[k] = in / n;
            }
        if (val[0] != val[1] || val[0] != val[2]) bad = 1;
        /* the combinations, warm, 200 calls each */
        double t0 = now_us();
        uint32_t s = 0;
        for (int i = 0; i < 200; i++) s ^= p4j_crc32c_cat(s, val[2] + i, n);
        double t1 = now_us();
        for (int i = 0; i < 200; i++) s ^= p4j_crc32c_cat(s, val[2] + i, (size_t)1 << 27);
        double t2 = now_us();
        sink += s;
        printf("%s n=%zu kw %.3f c/B %.3f i/B | p4j %.3f c/B %.3f i/B | raw %.3f c/B %.3f i/B | cat(n) %.2f us cat(128MiB) %.2f us | %s\n",
               argv[arg], n, best_c[0], best_i[0], best_c[1], best_i[1], best_c[2], best_i[2], (t1 - t0) / 200,
               (t2 - t1) / 200, val[0] == val[1] && val[0] == val[2] ? "same" : "DIFFER");
        free(x);
    }
    free(e);
    return bad;
}
