/* kjpg_tool: the kjpg codec (src/codecs/kjpg.c) on its own, for the model work of the JPEG lane.
 *
 *   kjpg_tool c in.jpg out.kjp        code (exit 2: not coded, the caller would keep its normal coding)
 *   kjpg_tool d in.kjp out.jpg size   decode to size bytes
 *   kjpg_tool t file...               code, decode, compare; one line per file: name, bytes, coded bytes (0: not coded),
 *                                     and with KJPG_RESEARCH the bits spent per part
 *   KJP=i=v,i=v,...                   research knobs (KJ_KNOB in the codec)
 * Build: cc -O2 -DKJPG_RESEARCH -o kjpg_tool benchmark/jpeg/kjpg_tool.c -lm
 * No timing here: sizes only. */
#include <stdio.h>
#include "../../src/codecs/kjpg.c"

static uint8_t *readf(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(1); }
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)l + 1); if (fread(b, 1, (size_t)l, f) != (size_t)l) { perror(p); exit(1); }
    fclose(f); *n = (size_t)l; return b;
}
static void writef(const char *p, const uint8_t *b, size_t n) { FILE *f = fopen(p, "wb"); if (!f || fwrite(b, 1, n, f) != n) { perror(p); exit(1); } fclose(f); }

int main(int argc, char **argv) {
#ifdef KJPG_RESEARCH
    static const int def[64] = { 22000, 250, 10, 250, 0 };
    memcpy(kj_P, def, sizeof def);
    const char *e = getenv("KJP");
    while (e && *e) { int i, v; if (sscanf(e, "%d=%d", &i, &v) == 2 && i >= 0 && i < 64) kj_P[i] = v; e = strchr(e, ','); if (e) e++; }
#endif
    if (argc < 3) { fprintf(stderr, "usage: kjpg_tool c in out | d in out size | t file...\n"); return 1; }
    if (argv[1][0] == 'c' && argc == 4) {
        size_t n; uint8_t *b = readf(argv[2], &n), *o = malloc(n + 1024);
        size_t z = kjpg_compress(b, n, o, n + 1024);
        if (!z) return 2;
        writef(argv[3], o, z); return 0;
    }
    if (argv[1][0] == 'd' && argc == 5) {
        size_t cn, n = (size_t)strtoull(argv[4], NULL, 10); uint8_t *b = readf(argv[2], &cn), *o = malloc(n + 1);
        if (kjpg_decompress(b, cn, o, n)) { fprintf(stderr, "kjpg_tool: corrupt\n"); return 1; }
        writef(argv[3], o, n); return 0;
    }
    int bad = 0;
    for (int a = 2; a < argc; a++) {
        size_t n; uint8_t *b = readf(argv[a], &n), *o = malloc(n + 1024), *r = malloc(n + 1);
#ifdef KJPG_RESEARCH
        memset(kj_cost, 0, sizeof kj_cost);
#endif
        size_t z = kjpg_compress(b, n, o, n + 1024);
        int ok = 1; uint32_t flags = 0;
        if (z) { ok = !kjpg_decompress(o, z, r, n) && !memcmp(r, b, n); flags = o[1]; }
        if (!ok) bad++;
        const char *nm = strrchr(argv[a], '/'); nm = nm ? nm + 1 : argv[a];
        printf("%s\t%zu\t%zu\t%s\t%u", nm, n, z, ok ? "ok" : "MISMATCH", flags);
#ifdef KJPG_RESEARCH
        for (int i = 0; i < 8; i++) printf("\t%.0f", kj_cost[i] / 8 / (2 + KJPG_VERIFY));
#endif
        printf("\n");
        free(b); free(o); free(r);
    }
    return bad ? 3 : 0;
}
