/* Writes the seeds of fuzz_kreflate (fuzz/corpus/kreflate) from zlib streams given as files:
 *   cc -O2 -Isrc fuzz/make_kreflate_seeds.c src/algo/kreflate.c -o mkseeds;  mkseeds OUTDIR stream.zlib...
 * Per stream: a zlib seed (selector 1), a raw-deflate seed (0), and the decoder seeds (3 and 2: raw length u16 | raw |
 * diff) when the content is under 64 KiB. The streams in the repository's corpus came from Python's zlib module
 * (levels 0, 1, 6, 9, the filtered, RLE, Huffman-only and fixed strategies, sync and full flushes) over small texts. */
#include "algo/kreflate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void save(const char *dir, const char *base, int sel, const uint8_t *a, size_t an, const uint8_t *b, size_t bn) {
    char nm[1024]; snprintf(nm, sizeof nm, "%s/%s.%d", dir, base, sel);
    FILE *f = fopen(nm, "wb"); if (!f) { perror(nm); exit(2); }
    fputc(sel, f);
    if (sel >= 2) { fputc((int)(an & 255), f); fputc((int)(an >> 8), f); }
    fwrite(a, 1, an, f); if (b) fwrite(b, 1, bn, f);
    fclose(f);
}
int main(int argc, char **argv) {
    if (argc < 3) return 2;
    for (int i = 2; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb"); if (!f) { perror(argv[i]); return 2; }
        static uint8_t z[1 << 20]; const size_t n = fread(z, 1, sizeof z, f); fclose(f);
        const char *base = strrchr(argv[i], '/'); base = base ? base + 1 : argv[i];
        uint8_t *raw, *diff; size_t rn, dn, used; krf_opts o = {0, 1000000, 0};
        save(argv[1], base, 1, z, n, NULL, 0);
        if (n > 6) save(argv[1], base, 0, z + 2, n - 6, NULL, 0);
        if (kolmo_reflate_zlib_analyse(z, n, &o, &raw, &rn, &diff, &dn, &used, NULL) == KRF_OK) {
            if (rn < 65536) save(argv[1], base, 3, raw, rn, diff, dn);
            free(raw); free(diff);
        }
        if (n > 6 && kolmo_reflate_analyse(z + 2, n - 6, &o, &raw, &rn, &diff, &dn, &used, NULL) == KRF_OK) {
            if (rn < 65536) save(argv[1], base, 2, raw, rn, diff, dn);
            free(raw); free(diff);
        }
    }
    return 0;
}
