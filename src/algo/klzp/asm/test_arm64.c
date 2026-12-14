/* SPDX-License-Identifier: Apache-2.0
 * Standalone experiment only. Build here with
 * cc -std=c11 -O2 test_arm64.c match_arm64.S -o /tmp/klzp-arm64
 */
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

extern size_t klzp_match_arm64(const uint8_t *, const uint8_t *, size_t);

static size_t reference(const uint8_t *a, const uint8_t *b, size_t n)
{
    size_t matched = 0;
    while (matched < n && a[matched] == b[matched]) ++matched;
    return matched < 4 ? 0 : matched;
}

int main(void)
{
    long page = sysconf(_SC_PAGESIZE);
    assert(page >= 512);
    size_t p = (size_t)page, count = 0;
    uint8_t *area = mmap(NULL, 4*p, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(area != MAP_FAILED);
    assert(!mprotect(area+p, p, PROT_NONE));
    assert(!mprotect(area+3*p, p, PROT_NONE));
    for (size_t n = 0; n <= 259; ++n) {
        uint8_t *a = area+p-n, *b = area+3*p-n;
        for (size_t i = 0; i < n; ++i) a[i] = b[i] = (uint8_t)(i*101+n);
        for (size_t i = 0; i <= n; ++i) {
            if (i < n) b[i] ^= (uint8_t)(1u << (i&7));
            assert(reference(a,b,n) == klzp_match_arm64(a,b,n));
            if (i < n) b[i] = a[i];
            ++count;
        }
        /* Real matches can overlap, with small, unaligned offsets. */
        for (size_t d = 1; d <= 32; ++d) {
            uint8_t *start = a-d;
            for (size_t i = 0; i < n+d; ++i) start[i] = (uint8_t)(i%d);
            assert(reference(start,a,n) == klzp_match_arm64(start,a,n));
            ++count;
        }
    }
    assert(!munmap(area,4*p));
    printf("KLZP arm64 prefix: %zu differential cases passed\n",count);
}
