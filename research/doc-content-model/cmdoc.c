/* Research harness: codec 7 model 4 on whole files with a chosen context mask, no planner and no container.
 * usage: cmdoc MASK FILE...   MASK: text | bin | doc | auto (what the encoder picks) | a hexadecimal mask
 * Prints name, bytes in, bytes out, mask per file and a total. CMDOC_VERIFY=1 decodes each stream and compares; CMDOC_S=k sets the table size shift.
 * Build from the repository root (after make):
 *   cc -O3 -ffp-contract=off -Isrc research/doc-content-model/cmdoc.c build/libkolmoarch.a -o build/cmdoc -lpthread -lm */
#include "../../src/kolmo.c"
#include <stdio.h>
int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: cmdoc text|bin|doc|auto|MASKHEX FILE...\n"); return 2; }
    if (getenv("CMDOC_S")) cm4_s_default = atoi(getenv("CMDOC_S"));   /* table size shift (default 5: n / 32 lines per context) */
    size_t tin = 0, tout = 0; const int verify = getenv("CMDOC_VERIFY") != NULL;
    for (int a = 2; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb"); if (!f) { perror(argv[a]); return 1; }
        fseek(f, 0, SEEK_END); size_t n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *in = malloc(n + 1), *out = malloc(n + n / 8 + 1024);
        if (!in || !out || fread(in, 1, n, f) != n) return 1;
        fclose(f);
        uint32_t mask = !strcmp(argv[1], "text") ? CM4_MASK_TEXT : !strcmp(argv[1], "bin") ? CM4_MASK_BIN : !strcmp(argv[1], "doc") ? CM4_MASK_DOC
                      : !strcmp(argv[1], "auto") ? cm4_mask_for(in, n) : (uint32_t)strtoul(argv[1], NULL, 16);
        size_t z = cm_compress_tm(in, n, out, n + n / 8 + 1024, 4, 0, cm4_tune, mask);
        if (verify) {
            uint8_t *d = malloc(n + 1);
            if (!z || !d || cm_decompress(out, z, d, n) || memcmp(d, in, n)) { printf("ROUND TRIP FAILED: %s\n", argv[a]); return 1; }
            free(d);
        }
        const char *b = strrchr(argv[a], '/'); printf("%s\t%zu\t%zu\t%08x\n", b ? b + 1 : argv[a], n, z, mask);
        tin += n; tout += z; free(in); free(out);
    }
    printf("TOTAL\t%zu\t%zu\n", tin, tout);
    return 0;
}
