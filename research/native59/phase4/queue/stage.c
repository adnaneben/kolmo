/* SPDX-License-Identifier: Apache-2.0
 * Based on the Phase 2 queue driver. Fixed reference spacing for direct
 * comparison. Hash and verify column and sample rows after measurement. */
#include "sort/sort.h"
#include "../inverse/pair.h"
#include "chains/chains.h"
#include <CommonCrypto/CommonDigest.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <time.h>

static void fail(const char *msg)
{
    fprintf(stderr, "native59: %s\n", msg);
    exit(2);
}

static FILE *open_file(const char *prefix, const char *suffix)
{
    char path[4096];
    int len = snprintf(path, sizeof path, "%s%s", prefix, suffix);
    if (len < 0 || (size_t)len >= sizeof path) fail("path too long");
    FILE *fp = fopen(path, "rb");
    if (!fp) fail(path);
    return fp;
}

static uint8_t *load(const char *prefix, const char *suffix, size_t len)
{
    FILE *fp = open_file(prefix, suffix);
    uint8_t *p = malloc(len + 1);
    if (!p || fread(p, 1, len, fp) != len || fgetc(fp) != EOF || ferror(fp))
        fail("missing memory or incorrect prepared file size");
    fclose(fp);
    return p;
}

typedef struct { long n, lz, primary, have, log; unsigned count; uint32_t rows[256]; } Metadata;

static Metadata metadata(const char *prefix)
{
    Metadata m = {.n=-1,.lz=-1,.primary=-1,.have=-1,.log=-1};
    FILE *fp = open_file(prefix, ".meta");
    char key[64];
    long value;
    int rc;
    while ((rc = fscanf(fp, "%63s %ld", key, &value)) == 2) {
        if (!strcmp(key, "n")) m.n = value;
        else if (!strcmp(key, "lz")) m.lz = value;
        else if (!strcmp(key, "primary")) m.primary = value;
        else if (!strcmp(key, "have_bwt")) m.have = value;
        else if (!strcmp(key,"rlog")) m.log=value;
        else if (!strcmp(key, "I")) {
            if (m.count>=256 || value<0 || value>134217728) fail("invalid row");
            m.rows[m.count++]=(uint32_t)value;
        }
    }
    if (rc != EOF || ferror(fp) || m.n < 0 || m.n > 134217728 ||
        m.lz < 0 || m.lz > m.n || m.have != (m.n >= 2) ||
        (m.have && (m.primary < 1 || m.primary > m.lz || m.rows[0] != m.primary || m.log<0 || m.log>27 ||
                    p3_row_count((uint32_t)m.lz,1u<<m.log)!=m.count)))
        fail("bad prepared metadata");
    fclose(fp);
    return m;
}

static double wall(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) fail("clock_gettime");
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static struct rusage usage(void)
{
    struct rusage u;
    if (getrusage(RUSAGE_SELF, &u)) fail("getrusage");
    return u;
}

static double cpu(void)
{
    struct rusage u = usage();
    return u.ru_utime.tv_sec + u.ru_utime.tv_usec * 1e-6 +
           u.ru_stime.tv_sec + u.ru_stime.tv_usec * 1e-6;
}

int stage_cell(char **argv,int workers) {
    int timed=!strcmp(argv[1],"run"),forward=!strcmp(argv[2],"sais_fwd");
    if ((!timed && strcmp(argv[1],"check")) || (forward && workers!=1)) fail("stage arguments");
    const char *prefix=argv[3];
    Metadata m=metadata(prefix);
    uint8_t *raw=load(argv[5],"",(size_t)m.n);
    if (!m.have) {
        free(raw);
        if (timed) printf("%s\t%d\t0\t0\t0\t0\t0\tna:no-bwt\n",argv[2],workers);
        return 0;
    }
    uint32_t n=(uint32_t)m.lz, step=1u<<m.log, samples[256]={0};
    uint8_t *pre=load(prefix,".lzp",n),*col=load(prefix,".bwt",n),*out=malloc(n+64);
    if (!out) fail("allocation");
    memcpy(out,forward?pre:col,n);
    kolmo_crew *crew=workers>1?kolmo_crew_create(workers):NULL;
    if (workers>1 && kolmo_crew_size(crew)!=workers) fail("crew");
    int pair=!strcmp(argv[2],"pair_inv");
    size_t bytes=forward?p3_sort_bytes(n):
        (pair?p4_pair_bytes(n,workers):p4_chain_bytes(n,workers));
    double w=0,c=0;
    long long rss=0;
    if (timed) { w=wall(); c=cpu(); }
    void *scratch=malloc(bytes?bytes:1);
    if (!scratch) fail("scratch");
    int rc=forward?p3_sort_sampled(pre,n,out,step,samples,m.count,scratch,bytes):
        (pair?p4_pair_inverse:p4_chain_inverse)(crew,workers,out,n,step,m.rows,m.count,out,scratch,bytes);
    free(scratch);
    if (timed) { w=wall()-w; c=cpu()-c; rss=usage().ru_maxrss; }
    if (rc || memcmp(out,forward?col:pre,n) ||
        (forward && memcmp(samples,m.rows,4*m.count))) fail("transform, column or sample mismatch");
    if (forward) {
        size_t b=p4_chain_bytes(n,1);
        void *arena=malloc(b);
        if (!arena || p4_chain_inverse(NULL,1,out,n,step,samples,m.count,out,arena,b) ||
            memcmp(pre,out,n)) fail("round trip");
        free(arena);
    }
    /* Column equality was checked before reusing out. Hash the equal
     * prepared column and all one-based sample rows, including primary. */
    unsigned char digest[CC_SHA256_DIGEST_LENGTH],le[1024];
    for (unsigned i=0;i<m.count;i++)
        for (unsigned j=0;j<4;j++) le[4*i+j]=(uint8_t)(m.rows[i]>>(8*j));
    CC_SHA256_CTX ctx;
    CC_SHA256_Init(&ctx);
    CC_SHA256_Update(&ctx,col,n);
    CC_SHA256_Update(&ctx,le,4*m.count);
    CC_SHA256_Final(digest,&ctx);
    if (timed) printf("%s\t%d\t%.9f\t%.9f\t%lld\t%u\t1\t",argv[2],workers,w,c,rss,n);
    printf("native:n4,arena=%zu,step=%u,primary=%ld,count=%u,column_rows_sha256=",bytes,step,m.primary,m.count);
    for (unsigned i=0;i<sizeof digest;i++) printf("%02x",digest[i]);
    putchar('\n');
    if (crew) kolmo_crew_destroy(crew);
    free(out); free(col); free(pre); free(raw);
    return 0;
}
