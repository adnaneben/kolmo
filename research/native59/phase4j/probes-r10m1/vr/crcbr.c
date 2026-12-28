/* SPDX-License-Identifier: Apache-2.0
 *
 * crcbr.c: verify:R10-review's test of lane SC's kw_crc32c_more() in each of kwrap_p4j.h's three CRC branches
 * (CLAUDE 2026-12-27 (verify:R10-review), new file, test only, not Codex code). verify.sh builds it four ways: arm64
 * with the CRC instruction ("hw"), arm64 with +nocrc ("table"), x86_64 with -msse4.2 ("hw") and x86_64 without
 * ("table", run under Rosetta). The shell's container word is now kw_crc32c_more() chained over the segments the codec
 * did not cover; the table branch is the only one that calls kw_crc32c() for crc == 0 and keeps a second table.
 * Checks, for every length 0..600 and 2,000 random lengths up to 300,000 cut at 1-6 random points: the chain equals
 * kw_crc32c() of the whole buffer and a bitwise oracle; chains continued from a random nonzero value equal the oracle.
 * kwrap_p4j.h is included as the shell includes it; its main() is renamed and its codec adapters are stubs.
 */
#include <stdint.h>
#include <stddef.h>
#define KW_NAME "crcbr"
#define KW_SEG_MAX ((size_t)1 << 27)
#define main kw_shell_main_unused
#include "kwrap_p4j.h"
#undef main
static size_t kw_cap(size_t n) { return n; }
__attribute__((unused)) static size_t kw_enc(const uint8_t *x, size_t n, uint8_t *y, size_t c, int t) { (void)x; (void)n; (void)y; (void)c; (void)t; return 0; }
__attribute__((unused)) static int kw_dec(const uint8_t *y, size_t z, uint8_t *x, size_t n, int t) { (void)y; (void)z; (void)x; (void)n; (void)t; return -1; }
__attribute__((unused)) static int kw_dec_rel(const uint8_t *y, size_t z, uint8_t *x, size_t n, int t, void (*r)(void *), void *c) { (void)y; (void)z; (void)x; (void)n; (void)t; (void)r; (void)c; return -1; }
static size_t kw_enc_crc(const uint8_t *x, size_t n, uint8_t *y, size_t c, int t, uint32_t *crc) { (void)x; (void)n; (void)y; (void)c; (void)t; (void)crc; return 0; }
static int kw_dec_rel_crc(const uint8_t *y, size_t z, uint8_t *x, size_t n, int t, void (*r)(void *), void *c, uint32_t *crc) { (void)y; (void)z; (void)x; (void)n; (void)t; (void)r; (void)c; (void)crc; return -1; }

static uint32_t oracle(uint32_t crc, const uint8_t *p, size_t n) {
    uint32_t c = ~crc;
    for (; n; p++, n--) { c ^= *p; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0x82f63b78u & (0u - (c & 1))); }
    return ~c;
}
static uint64_t rs = 77;
static uint64_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

int main(void) {
    enum { MAXN = 300000 };
    uint8_t *x = malloc(MAXN + 8);
    long cases = 0, fails = 0;
    for (int it = 0; it < 2601; it++) {
        size_t n = it <= 600 ? (size_t)it : (size_t)(rnd() % (MAXN + 1));
        size_t off = rnd() % 8; /* unaligned starts too */
        uint8_t *p = x + off;
        for (size_t i = 0; i < n; i++) p[i] = (uint8_t)rnd();
        int k = 1 + (int)(rnd() % 6);
        size_t cut[8] = {0};
        cut[k] = n;
        for (int i = 1; i < k; i++) cut[i] = rnd() % (n + 1);
        for (int i = 1; i < k; i++) for (int j = i + 1; j < k; j++) if (cut[j] < cut[i]) { size_t t = cut[i]; cut[i] = cut[j]; cut[j] = t; }
        uint32_t c = 0, seed = (uint32_t)rnd() | 1, c2 = seed;
        for (int i = 0; i < k; i++) {
            c = kw_crc32c_more(c, p + cut[i], cut[i + 1] - cut[i]);
            c2 = kw_crc32c_more(c2, p + cut[i], cut[i + 1] - cut[i]);
        }
        uint32_t want = oracle(0, p, n);
        cases++;
        if (c != want || kw_crc32c(p, n) != want || c2 != oracle(seed, p, n)) {
            fails++;
            printf("FAIL n=%zu k=%d off=%zu: chain %08x whole %08x seeded %08x want %08x / %08x\n", n, k, off, c,
                   kw_crc32c(p, n), c2, want, oracle(seed, p, n));
        }
    }
    printf("CRCBR %s kind=%s arch=%s cases=%ld fails=%ld\n", fails ? "FAIL" : "PASS", KW_CRC_KIND,
#if defined(__aarch64__)
           "arm64",
#else
           "x86_64",
#endif
           cases, fails);
    return fails ? 1 : 0;
}
