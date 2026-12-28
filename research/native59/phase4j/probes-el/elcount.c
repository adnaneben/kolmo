/* SPDX-License-Identifier: Apache-2.0
 *
 * elcount.c: the PJM encoder's coded decisions per block-sorted string, by kind (development tool).
 *
 * WHAT: includes model/pjm.c with PJ_STATS (its diagnostic counters, pj_cnt[]: class 0 tree header, 1 first
 *       length step (one per run), 2 later length steps, 3 mantissa bits, 4..15 head decisions by tree depth) and
 *       prints per FILE: name n runs header lensteps_later mantissa heads (all depths), after one pjm_enc_ws() with
 *       the given preset (the decisions are the same in every preset: same tree, same events). Used by
 *       probes-el/fit.py to split the encoder's instructions and cycles per head level, per run and per length step.
 * WHO:  Claude, 2026-12-26, lane EL (round 8). New file.
 *
 * Usage: elcount [-p PRESET] FILE...
 */
#define PJ_STATS 1
#include "pjm.c"
#include <stdio.h>

int main(int argc, char **argv) {
    int preset = PJM_LITE, arg = 1;
    if (arg + 1 < argc && !strcmp(argv[arg], "-p")) {
        static const char *const names[4] = {"lite", "mix", "fast", "strong"};
        for (int k = 0; k < 4; k++) if (!strcmp(argv[arg + 1], names[k])) preset = k;
        arg += 2;
    }
    printf("name\tn\truns\theader\tlen_later\tmantissa\theads\n");
    for (; arg < argc; arg++) {
        FILE *f = fopen(argv[arg], "rb");
        if (!f) { perror(argv[arg]); return 2; }
        fseek(f, 0, SEEK_END);
        size_t n = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *x = malloc(n + 1), *y = malloc(pjm_bound(n));
        if (!x || !y || fread(x, 1, n, f) != n) return 2;
        fclose(f);
        memset(pj_cnt, 0, sizeof pj_cnt);
        int err = 0;
        if (!pjm_enc_ws(x, n, y, pjm_bound(n), preset, NULL, &err)) return 3;
        unsigned long long heads = 0;
        for (int k = 4; k < 16; k++) heads += pj_cnt[k];
        const char *name = strrchr(argv[arg], '/');
        printf("%s\t%zu\t%llu\t%llu\t%llu\t%llu\t%llu\n", name ? name + 1 : argv[arg], n, pj_cnt[1], pj_cnt[0],
               pj_cnt[2], pj_cnt[3], heads);
        free(x); free(y);
    }
    return 0;
}
