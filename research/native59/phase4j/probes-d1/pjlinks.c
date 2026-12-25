// SPDX-License-Identifier: Apache-2.0
/* CLAUDE 2026-12-24 (lane D1): pjm_dec_links() under the model's own tests (plan/ROUND6.md lane D1, proof 4).
 *
 * model/pjtest.c compiled with -Dpjm_dec=probe_dec -Dpjm_dec_t=probe_dec_t (and model/pjm.c without them) calls these
 * instead: each runs the real decoder (its result is what pjtest sees, so every pjtest check is unchanged), then
 * pjm_dec_links() on the same stream (copied into an allocation of exactly z bytes), with a primary row and a layout
 * (plain or compact, alternately) taken from the call's number, into allocations of exactly the sizes the inverse
 * gives them (b4_inverse_scratch(): plain 4(n + 1); compact the chk table, then 3(n + 2) + 8 bytes), so that a
 * sanitizer build sees any write outside them. Checks:
 *   - the verdicts are equal (pjtest's corrupt steps: hundreds of damaged streams per string);
 *   - when both accept: the counts are the column's histogram; every row's entry is the one its column byte gets
 *     (plain: occ << 8 | c with occ the count of c in the rows before it; compact: the count within the row's block
 *     of 2^16 rows, 24 bits; the primary row has no byte and is not checked), and compact chk[b] is the count of every
 *     byte in the rows before block b (the totals for the blocks after the last row).
 * A failure prints "PJLINKS FAIL ..." and aborts; at exit "PJLINKS calls N checked N rejected-both N". Independent of
 * inverse.c: the expected entries are computed here from the decoded column. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pjm.h"

static unsigned long long pl_calls, pl_checked, pl_rejected, pl_compact;
static void pl_report(void) {
    fprintf(stderr, "PJLINKS calls %llu checked %llu (compact %llu) rejected-both %llu\n", pl_calls, pl_checked,
            pl_compact, pl_rejected);
}
static void pl_fail(const char *what, size_t n, size_t z, uint32_t p, size_t row) {
    fprintf(stderr, "PJLINKS FAIL %s n %zu z %zu primary %u row %zu\n", what, n, z, p, row);
    abort();
}
static uint32_t ld24(const uint8_t *q) { return (uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16; }
static void links_check(const unsigned char *stream, size_t z, const unsigned char *col, size_t n, int r0) {
    static int reg;
    if (!reg) { reg = 1; atexit(pl_report); }
    const unsigned long long k = pl_calls++;
    unsigned char *in = malloc(z ? z : 1);
    if (!in) abort();
    memcpy(in, stream, z);
    const int compact = (int)(k & 1);
    const uint32_t p = n ? (uint32_t)(1 + (k * 2654435761u + z) % n) : 0;
    const size_t nblk = ((n + 1) >> 16) + 1;
    PjmLinks K;
    memset(&K, 0, sizeof K);
    K.primary = p;
    uint32_t *map = NULL, *chk = NULL;
    uint8_t *pk = NULL;
    if (compact) {
        chk = malloc(nblk * 256 * sizeof *chk);
        pk = malloc(3 * (n + 2) + 8);
        if (!chk || !pk) abort();
        K.chk = chk; K.pk = pk; K.nblk = (uint32_t)nblk;
    } else {
        map = malloc(4 * (n + 1));
        if (!map) abort();
        K.map = map;
    }
    const int r1 = pjm_dec_links(in, z, n, &K);
    if ((r0 != 0) != (r1 != 0)) pl_fail(r0 ? "verdict: links accepted a refused stream" : "verdict: links refused",
                                        n, z, p, 0);
    if (r0) pl_rejected++;
    else {
        uint32_t h[256] = {0}, loc[256] = {0};
        for (size_t r = 0, x = 0; r <= n; r++) {
            if (compact && !(r & 0xFFFF)) {
                const size_t b = r >> 16;
                for (int c = 0; c < 256; c++) {
                    if (chk[b * 256 + c] != h[c]) pl_fail("chk", n, z, p, r);
                    loc[c] = 0;
                }
            }
            if (r == p) continue;
            const unsigned c = col[x++];
            if (compact) {
                if (ld24(pk + 3 * r) != ((loc[c] << 8 | c) & 0xFFFFFFu)) pl_fail("compact entry", n, z, p, r);
            } else if (map[r] != (h[c] << 8 | c)) pl_fail("plain entry", n, z, p, r);
            h[c]++;
            loc[c]++;
        }
        if (compact)
            for (size_t b = (n >> 16) + 1; b < nblk; b++)
                for (int c = 0; c < 256; c++) if (chk[b * 256 + c] != h[c]) pl_fail("chk after", n, z, p, b);
        if (memcmp(h, K.cnt, sizeof h)) pl_fail("counts", n, z, p, 0);
        pl_checked++;
        if (compact) pl_compact++;
    }
    free(map); free(chk); free(pk); free(in);
}
int probe_dec(const unsigned char *in, size_t z, unsigned char *bwt, size_t n);
int probe_dec_t(const unsigned char *in, size_t z, unsigned char *bwt, size_t n, int threads);
int probe_dec(const unsigned char *in, size_t z, unsigned char *bwt, size_t n) {
    const int r = pjm_dec(in, z, bwt, n);
    links_check(in, z, bwt, n, r);
    return r;
}
int probe_dec_t(const unsigned char *in, size_t z, unsigned char *bwt, size_t n, int threads) {
    const int r = pjm_dec_t(in, z, bwt, n, threads);
    links_check(in, z, bwt, n, r);
    return r;
}
