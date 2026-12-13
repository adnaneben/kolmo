/* The `e` tier's segment merge at levels 8-9 (KOLMO_T_REBUILD, src/core/compress.c): a frame with the bit is never
 * larger than the plain level's, and a failure of the count-only sizing pass never returns the merged frame unchecked.
 *  - a tar of two repeating binary members: -9e merges and is smaller than -9; both round-trip;
 *  - the sizing pass's index allocation forced to fail (kolmo_test_sizing_fail) after a merge: the call returns the
 *    plain -9 frame, byte for byte, through the buffer API and through kolmo_compress_file (coded again in place and
 *    truncated), never the merged length;
 *  - the bit at the same input, -T 1 and -T 4: the same frame.
 * Built against src/kolmo.c directly (the test seam is a static of compress.c). */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/kolmo.c"

static size_t tar_hdr(uint8_t *h, const char *name, size_t size) {
    memset(h, 0, 512); snprintf((char *)h, 100, "%s", name); memcpy(h + 100, "0000644", 7);
    snprintf((char *)h + 124, 12, "%011zo", size); h[156] = '0'; memcpy(h + 257, "ustar\0" "00", 8);
    memset(h + 148, ' ', 8); unsigned sum = 0; for (int i = 0; i < 512; i++) sum += h[i];
    snprintf((char *)h + 148, 8, "%06o", sum); h[155] = ' ';
    return 512 + (size + 511) / 512 * 512;
}
static int64_t enc(const uint8_t *in, size_t n, int e, int threads, uint8_t **out) {
    kolmo_params p; memset(&p, 0, sizeof p); assert(!kolmo_params_for_level(9, &p)); p.threads = threads;
    if (e) p.transforms |= KOLMO_T_REBUILD;
    size_t cap = kolmo_bound(n, &p); *out = malloc(cap); assert(*out);
    return kolmo_compress(in, n, *out, cap, &p);
}
static void roundtrip(const uint8_t *z, int64_t zn, const uint8_t *in, size_t n) {
    uint8_t *o = malloc(n); assert(o && kolmo_decompress(z, (size_t)zn, o, n, 2) == (int64_t)n && !memcmp(o, in, n)); free(o);
}
static int64_t enc_file(const uint8_t *in, size_t n, int e, uint8_t **out) {
    char ip[] = "/tmp/kolmo-rbm-in-XXXXXX", op[] = "/tmp/kolmo-rbm-out-XXXXXX";
    int ifd = mkstemp(ip), ofd = mkstemp(op); assert(ifd >= 0 && ofd >= 0); unlink(ip); unlink(op);
    assert(write(ifd, in, n) == (ssize_t)n);
    kolmo_params p; memset(&p, 0, sizeof p); assert(!kolmo_params_for_level(9, &p)); p.threads = 2;
    if (e) p.transforms |= KOLMO_T_REBUILD;
    int64_t z = kolmo_compress_file(ifd, ofd, n, &p, NULL, 0);
    if (z > 0) {
        off_t end = lseek(ofd, 0, SEEK_END); assert(end == (off_t)z);   /* the file holds exactly the frame */
        *out = malloc((size_t)z); assert(*out && pread(ofd, *out, (size_t)z, 0) == (ssize_t)z);
    }
    close(ifd); close(ofd);
    return z;
}

int main(void) {
    const size_t m = 3u << 19; size_t n = 0; uint8_t *t = calloc(2 * (m + 1024) + 1024, 1), *mem = malloc(m);
    uint64_t x = 88172645463325252ull;                   /* binary members (5-bit symbols): plain plans */
    for (size_t i = 0; i < m; i++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; mem[i] = (uint8_t)(x >> 59); }
    for (int i = 0; i < 2; i++) { char nm[16]; snprintf(nm, sizeof nm, "m%d", i); size_t at = n + 512; n += tar_hdr(t + n, nm, m); memcpy(t + at, mem, m); }
    n += 1024;

    uint8_t *zp, *ze, *ze4, *zf, *zff, *zpf;
    int64_t np = enc(t, n, 0, 2, &zp), ne = enc(t, n, 1, 2, &ze), ne4 = enc(t, n, 1, 4, &ze4);
    assert(np > 0 && ne > 0 && ne < np);                  /* the merge applies and wins */
    assert(ne4 == ne && !memcmp(ze4, ze, (size_t)ne));    /* the same frame at another thread count */
    roundtrip(zp, np, t, n); roundtrip(ze, ne, t, n);

    kolmo_test_sizing_fail = 1;                           /* the sizing pass cannot allocate its index */
    uint8_t *zx; int64_t nx = enc(t, n, 1, 2, &zx);
    assert(nx == np && !memcmp(zx, zp, (size_t)np));      /* the plain frame, never the unchecked merged one */
    int64_t nff = enc_file(t, n, 1, &zff), npf;
    kolmo_test_sizing_fail = 0;
    npf = enc_file(t, n, 0, &zpf);
    assert(npf == np && nff == np && !memcmp(zff, zpf, (size_t)np));   /* file path: plain, coded in place, truncated */
    int64_t nf = enc_file(t, n, 1, &zf);
    assert(nf == ne && !memcmp(zf, ze, (size_t)ne));      /* file path with a working sizing pass: the merged frame */

    printf("REBUILD MERGE TESTS PASSED (-9e %lld B < -9 %lld B; sizing failure -> the plain frame, buffer and file)\n", (long long)ne, (long long)np);
    free(zp); free(ze); free(ze4); free(zx); free(zf); free(zff); free(zpf); free(t); free(mem);
    return 0;
}
