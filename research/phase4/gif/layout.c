/* Exercise transformed layouts directly even when compression falls back. */
#include "algo/srb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int roundtrip(const uint8_t *layout, size_t bytes, const uint8_t *original, size_t n) {
    uint8_t *out = NULL; size_t len = 0;
    if (srb_inverse(layout, bytes, n, &out, &len) || n != len || memcmp(out, original, n)) return 0;
    free(out);
    if (srb_inverse(layout, bytes, n - 1, &out, &len) == 0) { free(out); return 0; }
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 2) return 1;
    FILE *f = fopen(argv[1],"rb");
    if (!f || fseek(f,0,SEEK_END)) return 1;
    long length = ftell(f);
    if (length < 2 || fseek(f,0,SEEK_SET)) return 1;
    size_t n = (size_t)length;
    uint8_t *input = malloc(n), *layout = NULL;
    if (!input || fread(input,1,n,f) != n || fclose(f)) return 1;
    srb_opts opts = {.kinds=1u<<SRB_K_GIF};
    srb_stats stats;
    size_t ln = 0;
    if (srb_forward(input,n,&opts,&layout,&ln,&stats) || !roundtrip(layout,ln,input,n)) return 2;
    unsigned order = 0, rank = 0, used = 0, motion = 0;
    if (srb_gif_display_order(input,n,layout,ln)) {
        if (!roundtrip(layout,ln,input,n)) return 3;
        order = 1;
        if (srb_gif_palette_layout(layout,ln)) {
            if (!roundtrip(layout,ln,input,n)) return 4;
            rank = 1;
        }
    } else if (stats.rebuilt[SRB_K_GIF] > 1) {
        size_t local_size = 0;
        uint8_t *local = NULL;
        if (srb_gif_local_layout(input,n,layout,ln,1,1,&local,&local_size,&used)) return 5;
        if (used && !roundtrip(local,local_size,input,n)) return 6;
        free(local);
        srb_gif_span spans[64];
        size_t count = srb_gif_layout_spans(input,n,layout,ln,spans,64);
        uint8_t *copy = malloc(ln);
        if (!copy) return 7;
        for (unsigned shift=0; shift<=SRB_GIF_MOTION_COUNT; ++shift) {
            memcpy(copy,layout,ln);
            int changed = 0;
            for (size_t i=1; i<count; ++i) {
                srb_gif_span a=spans[i-1], b=spans[i];
                if (a.width!=b.width || a.pixels!=b.pixels || a.interlaced || b.interlaced ||
                    b.pixels>SRB_GIF_TEMPORAL_MAX) continue;
                srb_gif_motion_xor(copy+b.offset,layout+b.offset,layout+a.offset,b.pixels,b.width,shift);
                copy[b.form_offset] |= (uint8_t)(2 | (shift<<2));
                copy[3]='2';
                changed=1;
            }
            if (!changed) break;
            if (!roundtrip(copy,ln,input,n)) return 8;
            ++motion;
        }
        free(copy);
    }
    printf("%u,%u,%u,%u,%u\n",stats.rebuilt[SRB_K_GIF],order,rank,used,motion);
    free(input); free(layout);
    return 0;
}
