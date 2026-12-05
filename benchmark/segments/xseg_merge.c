/* Research tool: compress a file at a CLI level with the internal KOLMO_T_XSEG_MERGE bit on or off (the levels 8-9
 * segment merge, an Ultra+ ingredient that no CLI flag sets yet). With "off" it writes the same frame as `kolmo -LEVEL`.
 *
 *   cc -O2 -Isrc benchmark/segments/xseg_merge.c build/libkolmo.a -lpthread -lm -o build/xseg-merge
 *   build/xseg-merge LEVEL THREADS on|off IN OUT
 */
#include "kolmo.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define KOLMO_T_XSEG_MERGE 128   /* internal bit of transforms (src/core/compress.c) */

int main(int argc, char **argv) {
    if (argc != 6 || (strcmp(argv[3], "on") && strcmp(argv[3], "off"))) {
        fprintf(stderr, "usage: %s LEVEL THREADS on|off IN OUT\n", argv[0]); return 2;
    }
    kolmo_params p; memset(&p, 0, sizeof p);
    if (kolmo_params_for_level(atoi(argv[1]), &p)) { fprintf(stderr, "bad level\n"); return 2; }
    p.threads = atoi(argv[2]);
    if (!strcmp(argv[3], "on")) p.transforms |= KOLMO_T_XSEG_MERGE;
    int fd = open(argv[4], O_RDONLY); struct stat st;
    if (fd < 0 || fstat(fd, &st)) { perror(argv[4]); return 1; }
    size_t n = (size_t)st.st_size;
    const uint8_t *in = n ? mmap(NULL, n, PROT_READ, MAP_PRIVATE, fd, 0) : (const uint8_t *)"";
    if (in == MAP_FAILED) { perror("mmap"); return 1; }
    size_t cap = kolmo_bound(n, &p); uint8_t *out = malloc(cap ? cap : 1);
    if (!out) { fprintf(stderr, "out of memory\n"); return 1; }
    int64_t z = kolmo_compress(in, n, out, cap, &p);
    if (z < 0) { fprintf(stderr, "kolmo_compress: %s\n", kolmo_strerror(z)); return 1; }
    FILE *f = fopen(argv[5], "wb");
    if (!f || fwrite(out, 1, (size_t)z, f) != (size_t)z || fclose(f)) { perror(argv[5]); return 1; }
    return 0;
}
