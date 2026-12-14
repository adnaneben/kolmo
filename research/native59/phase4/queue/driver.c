/* SPDX-License-Identifier: Apache-2.0
 * Process-per-cell driver for the isolated full pipeline. */
#define _DARWIN_C_SOURCE
#include "../parallel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <time.h>

static void fail(const char *msg)
{
    fprintf(stderr, "native59 phase4: %s\n", msg);
    exit(2);
}

static void *alloc(size_t bytes)
{
    if (bytes == SIZE_MAX) fail("unsupported size");
    void *p = malloc(bytes ? bytes : 1);
    if (!p) fail("allocation");
    return p;
}

static uint8_t *load(const char *path, size_t limit, size_t *n)
{
    FILE *fp = fopen(path, "rb");
    if (!fp || fseek(fp, 0, SEEK_END)) fail(path);
    long end = ftell(fp);
    if (end < 0 || (size_t)end > limit || fseek(fp, 0, SEEK_SET))
        fail("input length");
    *n = (size_t)end;
    uint8_t *p = alloc(*n);
    if (fread(p, 1, *n, fp) != *n || fgetc(fp) != EOF || ferror(fp) || fclose(fp))
        fail("input changed or unreadable");
    return p;
}

static double wall(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) fail("clock_gettime");
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static struct rusage usage(void)
{
    struct rusage r;
    if (getrusage(RUSAGE_SELF, &r)) fail("getrusage");
    return r;
}

static double cpu(struct rusage r)
{
    return r.ru_utime.tv_sec + r.ru_stime.tv_sec +
           (r.ru_utime.tv_usec + r.ru_stime.tv_usec) * 1e-6;
}

static void decode(kolmo_crew *crew,int workers,const uint8_t *frame, size_t len, uint8_t *out, size_t n, size_t bytes)
{
    void *w = alloc(bytes);
    if (p3_unpack_crew(frame, len, out, n, w, bytes, crew, workers)) fail("decode");
    free(w);
}

int stage_cell(char **argv,int workers);

int main(int argc, char **argv)
{
    if (argc != 6 || (strcmp(argv[4],"1") && strcmp(argv[4],"2") && strcmp(argv[4],"4") &&
                      strcmp(argv[4],"8") && strcmp(argv[4],"10") && strcmp(argv[4],"16")))
        fail("expected prep|check|run STAGE PREFIX T RAW");
    if (!strcmp(argv[2],"sais_fwd") || !strcmp(argv[2],"sais_inv") || !strcmp(argv[2],"pair_inv"))
        return stage_cell(argv,atoi(argv[4]));
    int prep = !strcmp(argv[1], "prep"), timed = !strcmp(argv[1], "run");
    if (!prep && !timed && strcmp(argv[1], "check")) fail("mode");
    const char *stage = argv[2], *suffix = strchr(stage, '_');
    int enc = suffix && !strcmp(suffix, "_enc");
    if (!suffix || (!enc && strcmp(suffix, "_dec")) || (prep && !enc)) fail("stage");
    int compete = !strncmp(stage,"compare_",8);
    int striped = !strncmp(stage,"striped_",8);
    int sampled = striped || !strncmp(stage,"sampled_",8);
    int workers = atoi(argv[4]);
    if (workers!=1 && !striped && !(sampled && !enc)) fail("unsupported workers for stage");
    unsigned coder = 0, chunk = 0;
    if (striped) { coder=7; chunk=20; }
    else if (!strncmp(stage, "adaptive_", 9)) coder = 7;
    else if (!strncmp(stage, "fast_", 5)) coder = 5;
    else if (!strncmp(stage, "split_", 6)) chunk = 16;
    else if (!sampled && !compete && strncmp(stage, "mixed_", 6)) fail("variant");

    char path[4096];
    int count = snprintf(path, sizeof path, "%s.%.*s.n4", argv[3], (int)(suffix-stage), stage);
    if (count < 0 || (size_t)count >= sizeof path) fail("prepared path too long");

    size_t n, len = 0;
    uint8_t *raw = load(argv[5], P3_LIMIT, &n);
    size_t cap = n + P3_HEADER;
    uint8_t *frame = enc ? alloc(cap) : load(path, cap, &len);
    uint8_t *back = enc ? NULL : alloc(n);
    size_t dec_bytes = sampled ? p3_sampled_dec_bytes(n) : p3_auto_dec_bytes(n);
    size_t bytes = enc ? (compete?p4_compare_bytes(n):p3_auto_enc_bytes(n)) : dec_bytes;
    kolmo_crew *crew=workers>1?kolmo_crew_create(workers):NULL;
    if (workers>1 && kolmo_crew_size(crew)!=workers) fail("crew unavailable");
    double w = 0, c = 0;
    long long rss = 0;
    if (timed) { w = wall(); c = cpu(usage()); }
    if (enc) {
        void *arena = alloc(bytes);
        int rc=compete?p4_compare(raw,n,frame,cap,&len,arena,bytes):
               sampled?p4_pack_crew(raw,n,frame,cap,&len,arena,bytes,coder,chunk,crew,workers):
                       p3_pack(raw,n,frame,cap,&len,arena,bytes,4,coder,chunk);
        if (rc)
            fail("encode");
        free(arena);
    } else {
        decode(crew,workers,frame, len, back, n, bytes);
    }
    if (timed) {
        w = wall() - w;
        struct rusage r = usage();
        c = cpu(r) - c;
        rss = r.ru_maxrss;
#ifndef __APPLE__
        rss *= 1024;
#endif
    }

    if (len < P3_HEADER || len > cap) fail("frame length");
    if (enc) {
        if (!prep) {
            size_t z;
            uint8_t *ref = load(path, cap, &z);
            if (len != z || memcmp(frame, ref, z)) fail("prepared frame differs");
            free(ref);
        }
        back = alloc(n);
        decode(NULL,1,frame, len, back, n, dec_bytes);
    }
    if (memcmp(raw, back, n)) fail("restoration");
    if (prep) {
        FILE *fp = fopen(path, "wbx");
        if (!fp || fwrite(frame, 1, len, fp) != len || fclose(fp)) fail(path);
    }
    if (timed)
        printf("%s\t%d\t%.9f\t%.9f\t%lld\t%zu\t1\tnative:n4,arena=%zu,raw=%zu,frame=%zu,shrinks=%d,filter=%u,coder=%u,shift=%u,sampled=%u\n",
               stage, workers, w, c, rss, enc ? len : n, bytes, n, len, len < n,
               frame[2] & 7u, ((unsigned)frame[2] >> 3)&15u, (unsigned)frame[3], (unsigned)frame[2]>>7);
    if (crew) kolmo_crew_destroy(crew);
    free(raw);
    free(back);
    free(frame);
    return 0;
}
