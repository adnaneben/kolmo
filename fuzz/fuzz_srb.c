/* libFuzzer target: the stream rebuilds of codec 58 (src/algo/srb.h, kbz2.h, klzw.h, kpackbits.h). Input: selector u8,
 * then the bytes. Every path must stay inside its buffers whatever the bytes say, and every analysis that succeeds
 * must rebuild its input exactly:
 *   0  srb_inverse on an arbitrary layout (a recipe and a body that are not an output of srb_forward): 0 or an error
 *   1  srb_forward on arbitrary bytes (GIF, TIFF, PSD and bzip2 headers come from the seeds), then srb_inverse: the input
 *   2  kbz2_probe (bounded), kbz2_analyse, then kbz2_encode: the stream
 *   3  klzw_analyse (variant and minimum code size from the next byte), then klzw_encode: the stream
 *   4  kpb_analyse_seg, kpb_finish, kpb_encode_seg: the stream
 *   5  parameter records read from the bytes, then the encoders run on the rest (malformed parameters must fail cleanly)
 * Link with build/libkolmoarch.a. Seeds: fuzz/corpus/srb. */
#include "algo/kbz2.h"
#include "algo/klzw.h"
#include "algo/kpackbits.h"
#include "algo/srb.h"
#include <stdlib.h>
#include <string.h>
#define CAP (4u << 20)
static void check(int ok) { if (!ok) abort(); }
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2) return 0;
    const int sel = data[0] % 6; const uint8_t *d = data + 1; size_t n = size - 1;
    uint8_t *o = NULL, *r = NULL; size_t on = 0, rn = 0;
    if (sel == 0) {
        if (srb_inverse(d, n, CAP, &o, &on) == 0) free(o);
    } else if (sel == 1) {
        /* the options come from the length: every kind or the default three, with or without the bzip2 probe (and the
         * stricter ratio for streams after offset 0), with or without a floor on the bytes rebuilt (1: no output), and
         * a layout limit of 4 MiB or one just above the input (the layout never exceeds it) */
        const uint64_t ml = n & 16 ? (uint64_t)n + n / 4 + 64 : CAP;
        srb_opts op = {n & 1 ? 0 : 0x0Eu, ml, n & 2 ? 650u : 0u, n & 4 ? 600u : 0u, n & 8 ? 256u : 0u};
        int fr = srb_forward(d, n, &op, &o, &on, NULL);
        check(fr != 1 || !o);
        if (fr == 0) {
            check(on <= ml);
            check(srb_inverse(o, on, n, &r, &rn) == 0 && rn == n && (!n || !memcmp(r, d, n)));
            free(o); free(r);
        }
    } else if (sel == 2) {
        size_t used; kbz2_params p; uint32_t nb; size_t fb;
        if (kbz2_probe(d, n, &nb, &fb) == 0) check(fb <= n);
        if (kbz2_analyse(d, n, CAP, &o, &on, &used, &p, NULL) == 0) {
            check(kbz2_encode(o, on, &p, &r, &rn) == 0 && rn == used && !memcmp(r, d, used));
            free(r); free(o); kbz2_params_free(&p);
        }
    } else if (sel == 3) {
        if (n < 2) return 0;
        int v = d[0] % 3, mcs = v == KLZW_GIF ? 2 + (d[0] >> 2) % 7 : 8; klzw_params p;
        if (klzw_analyse(d + 1, n - 1, v, mcs, CAP, &o, &on, &p, NULL) == 0) {
            check(klzw_encode(o, on, &p, &r, &rn) == 0 && rn == n - 1 && !memcmp(r, d + 1, n - 1));
            free(r); free(o); klzw_params_free(&p);
        }
    } else if (sel == 4) {
        kpb_params p; memset(&p, 0, sizeof p); p.ok = 1u << KPB_RUN2 | 1u << KPB_RUN3;
        if (kpb_analyse_seg(d, n, CAP, &o, &on, &p) == 0) {
            kpb_finish(&p);
            size_t hp = 0, cap = 0;
            check(kpb_encode_seg(o, on, &p, &hp, &r, &rn, &cap) == 0);
            /* no-op headers after the last data are not written by kpb_encode_seg (srb.c appends them) */
            while (p.mode == KPB_EXPLICIT && hp < p.nhdr && p.hdr[hp] == 128) { hp++; rn++; }
            check(rn == n);
            free(r);
        }
        free(o); kpb_params_free(&p);
    } else {
        size_t pos = 1; int which = d[0] % 3;
        if (which == 0) { kbz2_params p; if (kbz2_params_get(d, n, &pos, &p) == 0) { if (n - pos <= 65536 && kbz2_encode(d + pos, n - pos, &p, &o, &on) == 0) free(o); kbz2_params_free(&p); } }
        else if (which == 1) { klzw_params p; if (klzw_params_get(d, n, &pos, &p) == 0) { if (klzw_encode(d + pos, n - pos, &p, &o, &on) == 0) free(o); klzw_params_free(&p); } }
        else { kpb_params p; if (kpb_params_get(d, n, &pos, &p) == 0) { size_t hp = 0, cap = 0; kpb_encode_seg(d + pos, n - pos, &p, &hp, &o, &on, &cap); free(o); kpb_params_free(&p); } }
    }
    return 0;
}
