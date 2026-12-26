/* SPDX-License-Identifier: Apache-2.0
 *
 * elmaxd.c: the deepest leaf of the PJM encoder's tree for each FILE (development tool, lane EL).
 *
 * WHAT: includes model/pjm.c and prints per FILE: name n shaped maxd, where shaped and the depths come from
 *       choose_depths() (the encoder's own choice) and maxd is the deepest leaf (8 for the plain byte tree). Used to
 *       keep only probes-el/deepgen.py strings with maxd > LEAN_MAXD, which seg_encode() must send to seg_run() in
 *       fast (and to seg_run_enc() in mix and lite, where the depth does not matter).
 * WHO:  Claude, 2026-12-26, lane EL (round 8). New file.
 *
 * Usage: elmaxd FILE...
 */
#include "pjm.c"
#include <stdio.h>

int main(int argc, char **argv) {
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb");
        if (!f) { perror(argv[a]); return 2; }
        fseek(f, 0, SEEK_END);
        size_t n = (size_t)ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *x = malloc(n + 1);
        if (!x || fread(x, 1, n, f) != n) return 2;
        fclose(f);
        uint8_t depth[256], heads[256];
        uint64_t runs = 0;
        int shaped = choose_depths(x, n, depth, &runs, heads);
        unsigned maxd = 0;
        for (int c = 0; c < 256; c++)
            if (heads[c] && depth[c] > maxd) maxd = depth[c];
        const char *name = strrchr(argv[a], '/');
        printf("%s\t%zu\t%d\t%u\n", name ? name + 1 : argv[a], n, shaped, maxd);
        free(x);
    }
    return 0;
}
