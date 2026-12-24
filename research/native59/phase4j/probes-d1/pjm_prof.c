/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane D1): probe only. pjm_dec_t() timed (frame.c is compiled with -Dpjm_dec_t=pjm_dec_t_prof),
 * and the exit report of prof_d1.h. */
#include "prof_d1.h"
#include "model/pjm.h"
uint64_t d1_ns[D1_N];
int pjm_dec_t_prof(const unsigned char *in, size_t z, unsigned char *bwt, size_t n, int threads);
int pjm_dec_t_prof(const unsigned char *in, size_t z, unsigned char *bwt, size_t n, int threads) {
    uint64_t t = d1_now();
    int r = pjm_dec_t(in, z, bwt, n, threads);
    uint64_t d = d1_now() - t;
    d1_ns[D1_MODEL] += d;
    fprintf(stderr, "D1PJM n %zu z %zu ns %llu\n", n, z, (unsigned long long)d);
    return r;
}
/* CLAUDE 2026-12-24 (lane D1): and pjm_dec_links() (frame.c compiled with -Dpjm_dec_links=pjm_dec_links_prof) */
int pjm_dec_links_prof(const unsigned char *in, size_t z, size_t n, PjmLinks *K);
int pjm_dec_links_prof(const unsigned char *in, size_t z, size_t n, PjmLinks *K) {
    uint64_t t = d1_now();
    int r = pjm_dec_links(in, z, n, K);
    uint64_t d = d1_now() - t;
    d1_ns[D1_MODEL] += d;
    fprintf(stderr, "D1PJML n %zu z %zu ns %llu\n", n, z, (unsigned long long)d);
    return r;
}
__attribute__((destructor)) static void d1_report(void) {
    for (int s = 0; s < D1_N; s++) fprintf(stderr, "D1 %s %llu\n", d1_name[s], (unsigned long long)d1_ns[s]);
}
