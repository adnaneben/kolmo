/* Native window 2. Read the frozen reference's prepared data only.
 * This driver never generates auxiliary rows. SPDX-License-Identifier: Apache-2.0 */
#include "algo/kbwt/kbwt.h"
#include "algo/ksa/ksa.h"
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

typedef struct { long n, lz, primary, first, have; } Metadata;

static Metadata metadata(const char *prefix)
{
    Metadata m = {-1, -1, -1, -1, -1};
    FILE *fp = open_file(prefix, ".meta");
    char key[64];
    long value;
    int seen_first = 0, rc;
    while ((rc = fscanf(fp, "%63s %ld", key, &value)) == 2) {
        if (!strcmp(key, "n")) m.n = value;
        else if (!strcmp(key, "lz")) m.lz = value;
        else if (!strcmp(key, "primary")) m.primary = value;
        else if (!strcmp(key, "have_bwt")) m.have = value;
        else if (!strcmp(key, "I") && !seen_first) {
            seen_first = 1;
            m.first = value;
        }
    }
    if (rc != EOF || ferror(fp) || m.n < 0 || m.n > 134217728 ||
        m.lz < 0 || m.lz > m.n || m.have != (m.n >= 2) ||
        (m.have && (m.primary < 1 || m.primary > m.lz || m.first != m.primary)))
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

static int transform(int forward, const uint8_t *src, uint32_t n,
                     uint8_t *out, uint32_t *primary, size_t bytes)
{
    uint32_t *sa = forward ? malloc(n * sizeof *sa) : NULL;
    void *work = bytes ? malloc(bytes) : NULL;
    int rc = -1;
    if (!bytes || work) {
        if (!forward) rc = kbwt_inverse_work(src, n, *primary, out, work, bytes);
        else if (sa && !ksa_induced(src, n, sa, work, bytes))
            rc = kbwt_forward(src, n, sa, out, primary);
    }
    free(work);
    free(sa);
    return rc;
}

int main(int argc, char **argv)
{
    if (argc != 6 || (strcmp(argv[1], "run") && strcmp(argv[1], "check")) ||
        (strcmp(argv[2], "sais_fwd") && strcmp(argv[2], "sais_inv")) || strcmp(argv[4], "1"))
        fail("expected run|check sais_fwd|sais_inv PREFIX 1 RAW");
    const int timed = !strcmp(argv[1], "run"), forward = !strcmp(argv[2], "sais_fwd");
    const char *prefix = argv[3];
    Metadata m = metadata(prefix);
    uint8_t *raw = load(argv[5], "", (size_t)m.n);
    if (!m.have) {
        free(raw);
        if (timed) printf("%s\t1\t0.000000\t0.000000\t0\t0\t0\tna:no-bwt\n", argv[2]);
        return 0;
    }
    uint32_t n = (uint32_t)m.lz, primary = forward ? 0 : (uint32_t)m.primary;
    uint8_t *in = load(prefix, forward ? ".lzp" : ".bwt", n);
    uint8_t *ref = load(prefix, forward ? ".bwt" : ".lzp", n);
    uint8_t *out = malloc((size_t)n + 64);
    if (!out) fail("output allocation");
    memcpy(out, in, n); /* pre-touch, same residency as the reference */
    size_t bytes = forward ? ksa_induced_bytes(n) : kbwt_inverse_bytes(n);
    if (bytes == SIZE_MAX) fail("unsupported size");

    double w = 0, c = 0;
    long long rss = 0;
    if (timed) { w = wall(); c = cpu(); }
    int rc = transform(forward, in, n, out, &primary, bytes);
    if (timed) {
        w = wall() - w;
        c = cpu() - c;
        rss = usage().ru_maxrss;
#ifndef __APPLE__
        rss *= 1024;
#endif
    }

    if (rc || primary != (uint32_t)m.primary || memcmp(out, ref, n))
        fail("stage failed or prepared bytes/primary differ");
    if (forward) {
        uint8_t *restored = malloc(n);
        if (!restored || kbwt_inverse(out, n, primary, restored) || memcmp(restored, in, n))
            fail("round trip failed");
        free(restored);
    }
    free(out);
    free(ref);
    free(in);
    free(raw);
    if (timed)
        printf("%s\t1\t%.6f\t%.6f\t%lld\t%u\t1\tnative:scalar,no-aux,out-of-place\n",
               argv[2], w, c, rss, n);
    return 0;
}
