/* SPDX-License-Identifier: Apache-2.0
 * Either included from the temporary overlay, or linked separately against
 * unmodified main for stock compression, transform checks and cross-reads. */
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
#include "kolmo.h"
#include "algo/pdfflate.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef OVERLAY
#include "meter.h"
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "failed line %d %s\n", __LINE__, #x); exit(1); } } while (0)
static size_t decline(void *ctx, const uint8_t *s, size_t n) {
    (void)ctx; (void)s; (void)n; meters.filtered++;
    return 0;
}
#ifdef OVERLAY
/* Retain the previous experiment's entire second pass as a control. */
int kolmo_pdfd_forward(const uint8_t *s, size_t n, const kolmo_pdfd_opts *o,
                      uint8_t **z, size_t *l, kolmo_pdfd_stats *st) {
    CHECK(o && st);
    int rc = scan(s, n, o, z, l, st);
    if (rc) return rc;
    uint64_t cap = meters.ceiling;
    if (policy == RESERVE && !o->trial && o->min_comp == 1024 && cap > n &&
        !st->jpeg_seen && !st->lzw_seen && !st->fonts && !st->type1 && !st->reflated &&
        st->rebuilt == 1 && st->streams >= 2 && st->deflate_bytes * 8 < n &&
        st->inflated_bytes > (cap-n)/2) {
        kolmo_pdfd_kinds ck;
        meters.extra_census++;
        kolmo_pdfd_census(s, n, o->min_comp, NULL, &ck);
        if (ck.flate && ck.streams == st->streams && !ck.dct_gated && !ck.dct_other && !ck.lzw) {
            kolmo_pdfd_opts alt = *o;
            alt.trial = decline;
            alt.trial_min = (cap-n)/2+1;
            free(*z); *z = NULL; *l = 0;
            rc = scan(s, n, &alt, z, l, st);
            if (rc) return rc;
        }
    }
    meters.st = *st;
    meters.pdx = *l;
    meters.scratch = kolmo_pdfd_scratch(*z, *l, o->codecs, NULL);
    CHECK(meters.scratch > 0 && meters.layout <= meters.ceiling);
    return 0;
}
#endif

static uint8_t *load(const char *name, size_t *len) {
    FILE *f = fopen(name, "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    long n = ftell(f);
    CHECK(n > 0 && n <= (64 << 20) && !fseek(f, 0, SEEK_SET));
    uint8_t *s = malloc((size_t)n);
    CHECK(s && fread(s, 1, (size_t)n, f) == (size_t)n && !fclose(f));
    *len = (size_t)n;
    return s;
}
static void save(const char *name, const uint8_t *z, size_t len) {
    FILE *f = fopen(name, "wb");
    CHECK(f && fwrite(z, 1, len, f) == len && !fclose(f));
}
static void verify_layout(const uint8_t *s, size_t n, const uint8_t *z, size_t len) {
    size_t got;
    uint8_t *back = malloc(n + 1);
    CHECK(back);
    back[n] = 0xa5;
    CHECK(!kolmo_pdfd_inverse_into(z, len, back, n, &got, NULL));
    CHECK(got == n && !memcmp(s, back, n) && back[n] == 0xa5);
    back[n-1] = 0x3c;
    CHECK(kolmo_pdfd_inverse_into(z, len, back, n-1, &got, NULL));
    CHECK(back[n-1] == 0x3c && back[n] == 0xa5);
    free(back);
}

int main(int argc, char **argv) {
#ifdef __APPLE__
    CHECK(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0) && qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    CHECK(argc >= 5);
    size_t n, len = 0;
    uint8_t *s = load(argv[2], &n), *z = NULL;
    policy = atoi(argv[4]);
    CHECK(policy >= FIRST && policy <= PROVED);
    int pdf = 0;
    int64_t declaration = 0;
    if (!strcmp(argv[1], "layout")) {
        CHECK(argc == 10);
        kolmo_pdfd_opts o = { .min_comp=(uint32_t)strtoul(argv[5], NULL, 10),
            .kinds=(uint32_t)strtoul(argv[6], NULL, 10), .max_layout=strtoull(argv[7], NULL, 10),
            .max_inflate=(size_t)strtoull(argv[8], NULL, 10), .trial=atoi(argv[9]) ? decline : NULL };
        kolmo_pdfd_stats st;
        CHECK(!kolmo_pdfd_forward(s, n, &o, &z, &len, &st));
        meters.st = st;
        meters.pdx = len;
        meters.scratch = kolmo_pdfd_scratch(z, len, NULL, NULL);
        CHECK(meters.scratch);
        save(argv[3], z, len);
    } else if (!strcmp(argv[1], "check")) {
        z = load(argv[3], &len);
        verify_layout(s, n, z, len);
    } else {
        CHECK(argc == 9);
        kolmo_params q = {.threads=atoi(argv[5]), .mem_limit=strtoull(argv[6], NULL, 10)};
        CHECK(!kolmo_params_for_level(atoi(argv[7]), &q));
        if (atoi(argv[8])) q.transforms |= KOLMO_T_REBUILD;
        if (!strcmp(argv[1], "encode")) {
            size_t cap = kolmo_bound(n, &q);
            z = malloc(cap);
            CHECK(z);
            int64_t l = kolmo_compress(s, n, z, cap, &q);
            CHECK(l >= 52);
            len = (size_t)l;
            save(argv[3], z, len);
        } else {
            CHECK(!strcmp(argv[1], "decode"));
            z = load(argv[3], &len);
            uint8_t *back = malloc(n+1);
            CHECK(back);
            back[n] = 0x55;
            kolmo_decode_limits d = {.max_output_bytes=n, .max_memory=q.mem_limit};
            CHECK(kolmo_decompress_limited(z, len, back, n, q.threads, &d) == (int64_t)n);
            CHECK(back[n] == 0x55 && !memcmp(back, s, n));
            declaration = kolmo_decode_memory(z, len);
            CHECK(declaration > 1);
            d.max_memory = (uint64_t)declaration - 1;
            CHECK(kolmo_decompress_limited(z, len, back, n, q.threads, &d) == KOLMO_ERR_MEMORY);
            free(back);
        }
        pdf = z[44] == 20 && z[45] == 15 && z[48] == 12;
        declaration = kolmo_decode_memory(z, len);
        CHECK(declaration > 0 && (uint64_t)declaration <= q.mem_limit);
    }
    const kolmo_pdfd_stats *st = &meters.st;
    uint64_t values[] = {len, pdf, (uint64_t)declaration, meters.scans, meters.extra_census,
        meters.skipped_layout, meters.attempts, meters.swaps, meters.calls, meters.trials,
        meters.exact_hits, meters.krf_calls, meters.diff_hits, meters.compares, meters.compare_bound,
        meters.work, meters.limit, meters.waste, meters.layout, meters.allocated, meters.ceiling,
        meters.filtered, meters.inflated_streams, meters.inflated_bytes, meters.state_bytes,
        meters.pdx, meters.scratch, st->streams, st->matched, st->rebuilt, st->deflate_bytes,
        st->inflated_bytes, st->reflated, st->diff_bytes, st->type1, st->fonts, st->font_in, st->font_out,
        st->jpeg_seen, st->jpeg, st->jpeg_in, st->jpeg_out, st->lzw_seen, st->lzw, st->lzw_in, st->lzw_out};
    for (size_t k=0; k<sizeof values / sizeof *values; k++)
        printf("%s%" PRIu64, k ? "," : "", values[k]);
    puts("");
    free(s);
    free(z);
    return 0;
}
