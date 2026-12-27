/* SPDX-License-Identifier: Apache-2.0
 *
 * lcid.c: check of lane LC's identity (model/pjm.c, "THE ENCODERS' CODER ON (lo, r)").
 *
 * WHAT: for 1 <= r < 2^32 and 1 <= p <= 65535, with t = floor(r p / 2^16) (the base's step, hi - lo times p >> 16):
 *         umulh(r, p << 48 | 1)  == t           (the base's bit-1 entry; lane J's no-carry argument)
 *         umulh(r, p << 48)      == t           (the base's bit-0 entry)
 *         umulh(r, ~(p << 48))   == r - 1 - t   (lane LC's bit-0 entry)
 *         lc_entry(p, bit) == bit ? p << 48 | 1 : ~(p << 48), its bit 0 set, its bit 1 == !bit
 *       and the fallback formula of lc_range() without a 128-bit type gives the same value. Checked: every p against
 *       r in {1, 2, 3, 255, 256, 2^16 - 1, 2^16, 2^24 - 1, 2^24, 2^24 + 1, 2^31, 2^32 - 2, 2^32 - 1}; every p against
 *       1,000 random r; 10^6 random (r, p) pairs. Prints the counts; exit 3 on any failure.
 * WHO:  Claude, 2026-12-27, lane LC (round 10). New file, not Codex code.
 */
#include <stdint.h>
#include <stdio.h>

static uint32_t mh(uint32_t r, uint64_t e) { return (uint32_t)(((unsigned __int128)r * e) >> 64); }
static uint64_t entry(uint32_t p, int bit) { return ((uint64_t)p << 48 ^ ((uint64_t)(unsigned)bit - 1u)) | 1u; }
static uint32_t fallback(uint32_t r, uint64_t E) { /* lc_range() without __int128 */
    const uint32_t t = (uint32_t)(((uint64_t)r * (uint32_t)((E & 2 ? ~E : E) >> 48)) >> 16);
    return E & 2 ? r - 1u - t : t;
}
static uint64_t s = 0x243F6A8885A308D3ull;
static uint64_t rnd(void) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
static long checks, fails;
static void one(uint32_t r, uint32_t p) {
    const uint32_t t = (uint32_t)(((uint64_t)r * p) >> 16);
    const uint64_t e1 = entry(p, 1), e0 = entry(p, 0);
    int bad = mh(r, (uint64_t)p << 48 | 1) != t || mh(r, (uint64_t)p << 48) != t || mh(r, ~((uint64_t)p << 48)) != r - 1 - t;
    bad |= e1 != ((uint64_t)p << 48 | 1) || e0 != ~((uint64_t)p << 48) || !(e1 & 1) || !(e0 & 1) || (e1 & 2) || !(e0 & 2);
    bad |= mh(r, e1) != t || mh(r, e0) != r - 1 - t || fallback(r, e1) != t || fallback(r, e0) != r - 1 - t;
    checks++;
    if (bad && fails++ < 10) fprintf(stderr, "FAIL r %u p %u\n", r, p);
}
int main(void) {
    static const uint32_t R[] = {1, 2, 3, 255, 256, 65535, 65536, (1u << 24) - 1, 1u << 24, (1u << 24) + 1, 1u << 31,
                                 0xFFFFFFFEu, 0xFFFFFFFFu};
    for (unsigned i = 0; i < sizeof R / sizeof R[0]; i++)
        for (uint32_t p = 1; p <= 65535; p++) one(R[i], p);
    const long b = checks;
    for (int i = 0; i < 1000; i++) {
        uint32_t r = (uint32_t)rnd();
        if (!r) r = 1;
        for (uint32_t p = 1; p <= 65535; p++) one(r, p);
    }
    const long c = checks;
    for (int i = 0; i < 1000000; i++) {
        uint32_t r = (uint32_t)(rnd() >> (rnd() & 31)); /* all magnitudes */
        if (!r) r = 1;
        one(r, 1 + (uint32_t)(rnd() % 65535));
    }
    printf("LCID boundary %ld, random-r x all-p %ld, random pairs %ld, failures %ld\n", b, c - b, checks - c, fails);
    return fails ? 3 : 0;
}
