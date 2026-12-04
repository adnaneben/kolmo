/* Evaluation driver of kreflate (research/reflate/README.md). Not built by `make`, not shipped.
 *   krfeval [-p permille] [-r rawout] PACK INDEX
 * PACK holds deflate streams back to back; INDEX has one line per stream: offset length format tag, format z (zlib
 * wrapper) or r (raw deflate). Prints one TSV row per stream:
 *   tag  format  stream bytes  status  raw bytes  diff bytes  preset  blocks  tokens  matches  predicted  used
 * and, with -r, appends the raw content of every reconstructed stream to rawout (for kolmo and xz). Each result is
 * rebuilt once more here and compared with the stream. */
#include "algo/kreflate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    krf_opts o; memset(&o, 0, sizeof o);
    const char *rawout = NULL; int a = 1;
    for (; a + 1 < argc && argv[a][0] == '-'; a += 2) {
        if (!strcmp(argv[a], "-p")) o.max_diff_permille = (uint32_t)strtoul(argv[a + 1], NULL, 10);
        else if (!strcmp(argv[a], "-r")) rawout = argv[a + 1];
        else break;
    }
    if (argc - a != 2) { fprintf(stderr, "usage: krfeval [-p permille] [-r rawout] PACK INDEX\n"); return 2; }
    FILE *f = fopen(argv[a], "rb"), *ix = fopen(argv[a + 1], "r"), *ro = rawout ? fopen(rawout, "wb") : NULL;
    if (!f || !ix || (rawout && !ro)) { perror("open"); return 2; }
    fseek(f, 0, SEEK_END); const long fn = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *pack = malloc((size_t)fn + 1);
    if (!pack || fread(pack, 1, (size_t)fn, f) != (size_t)fn) { perror("read"); return 2; }
    long off, len; char fmt[8], tag[512]; int bad = 0;
    while (fscanf(ix, "%ld %ld %7s %511s", &off, &len, fmt, tag) == 4) {
        if (off < 0 || len < 0 || off + len > fn) { fprintf(stderr, "bad index line\n"); return 2; }
        uint8_t *raw = NULL, *diff = NULL, *back = NULL; size_t rn = 0, dn = 0, used = 0, bn = 0; krf_info inf;
        const uint8_t *s = pack + off;
        const int z = fmt[0] == 'z';
        int e = z ? kolmo_reflate_zlib_analyse(s, (size_t)len, &o, &raw, &rn, &diff, &dn, &used, &inf)
                  : kolmo_reflate_analyse(s, (size_t)len, &o, &raw, &rn, &diff, &dn, &used, &inf);
        if (!e) {
            const int e2 = z ? kolmo_reflate_zlib_rebuild(raw, rn, diff, dn, used, &back, &bn) : kolmo_reflate_rebuild(raw, rn, diff, dn, used, &back, &bn);
            if (e2 || bn != used || memcmp(back, s, used)) { e = -99; bad++; }
        }
        printf("%s\t%s\t%ld\t%d\t%zu\t%zu\t%u\t%u\t%llu\t%llu\t%llu\t%zu\n", tag, fmt, len, e, rn, dn, e ? 0 : inf.preset, e ? 0 : inf.blocks,
               e ? 0ull : (unsigned long long)inf.tokens, e ? 0ull : (unsigned long long)inf.matches, e ? 0ull : (unsigned long long)inf.predicted, used);
        if (!e && ro) fwrite(raw, 1, rn, ro);
        free(raw); free(diff); free(back);
    }
    if (ro) fclose(ro);
    return bad ? 1 : 0;
}
