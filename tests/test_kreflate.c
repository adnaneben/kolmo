/* kreflate (src/algo/kreflate.c): exact reconstruction of deflate streams. `make check-kreflate`.
 *
 * Kolmo links no zlib, so the streams come from two places: (1) streams that zlib 1.2.12 wrote for one short text at
 * levels 1, 6 and 9 and stored (level 0), embedded below; (2) a small deflate writer in this file that makes valid
 * streams no real encoder would: random literal/match choices (far and near distances, 258 written as code 284 + 31,
 * distance 32768), stored blocks with non-zero padding bits, empty blocks, fixed and dynamic blocks with arbitrary
 * complete codes and arbitrary run-length coding of the code lengths. Every stream must come back bit for bit, the
 * analysis must be deterministic, and the errors must be the documented ones. Then the decoder is given damaged
 * diffs and damaged raw bytes: it may fail or return other bytes, but must stay in bounds (run under ASan/UBSan). */
#include "algo/kreflate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static uint64_t rs = 0x243f6a8885a308d3ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 16); }

/* ---- zlib 1.2.12 streams of TEXT (zlib wrapper), levels 1, 6, 9 and 0 ---- */
static const char TEXT[] =
    "the quick brown fox jumps over the lazy dog. the lazy dog sleeps; the quick brown fox jumps again, "
    "and again the quick brown fox jumps over the lazy dog, while the dog (lazy as ever) sleeps on. "
    "0123456789 0123456789 0123456789 the end of the quick brown fox.";
static const char *const ZHEX[] = {
    "78017d8f4b0ec2300c44af324b90aa08285f711ad3ba6d688843d31f9c9e10b1a928ecc61edbf3dc568c7ba7b31a9746068b42465cbb9bf3909e1bb4c136f47c2097524d2a78c3ecfc3936e72f5049da26209b23ca3fa35f6109864a1b8e2b211b8b48411e1cb0969f70885558ad37e976b73f1c4f3fe4fb070e0c52cc01a817f03056c7",
    "789c7d4ec90e823014fc953962421a17dce2d73ce101d5da879445fd7a4ae562446fb365669a92716f757ac5b996de2297072eedad72908e6b34de36f47a2293427d3038c35cb95310e71ba8206d6390cddef04ff46b2c465f6ac3411bd7a2609003fbe4621a875885e56abd49b6bbfde1f8038e15ec3f483e77400df03056c7",
    "78da7d4ec90e823014fc953962421a17dce2d73ce101d5da879445fd7a4ae562446fb365669a92716f757ac5b996de2297072eedad72908e6b34de36f47a2293427d3038c35cb95310e71ba8206d6390cddef04ff46b2c465f6ac3411bd7a2609003fbe4621a875885e56abd49b6bbfde1f8038e15ec3f483e77400df03056c7",
};

static size_t unhex(const char *h, uint8_t *o) {
    size_t n = 0;
    for (; h[0] && h[1]; h += 2) { unsigned v; sscanf(h, "%2x", &v); o[n++] = (uint8_t)v; }
    return n;
}

/* ---- a deflate writer for arbitrary valid streams ---- */
typedef struct { uint8_t *p; size_t n, cap; uint64_t bb; int bc; } bw;
static void put(bw *w, uint32_t v, int k) {
    w->bb |= (uint64_t)v << w->bc; w->bc += k;
    while (w->bc >= 8) { if (w->n < w->cap) w->p[w->n++] = (uint8_t)w->bb; w->bb >>= 8; w->bc -= 8; }
}
static const uint16_t LB[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t LE[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t DB[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t DE[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
static const uint8_t ORD[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

static void codes(const uint8_t *len, int n, uint16_t *code) {
    uint16_t cnt[16] = {0}, next[16]; unsigned c = 0;
    for (int i = 0; i < n; i++) cnt[len[i]]++;
    cnt[0] = 0;
    for (int l = 1; l <= 15; l++) { c = (c + cnt[l - 1]) << 1; next[l] = (uint16_t)c; }
    for (int i = 0; i < n; i++) {
        unsigned cd, rev = 0;
        if (!len[i]) continue;
        cd = next[len[i]]++;
        for (int k = 0; k < len[i]; k++) rev |= ((cd >> k) & 1) << (len[i] - 1 - k);
        code[i] = (uint16_t)rev;
    }
}
/* a complete code over the symbols with used[i] != 0 (at least two): lengths k - 1 and k */
static void balanced(const uint8_t *used, int n, uint8_t *len) {
    int m = 0, k = 1, short_ones, seen = 0;
    for (int i = 0; i < n; i++) m += used[i] != 0;
    while ((1 << k) < m) k++;
    short_ones = (1 << k) - m;
    for (int i = 0; i < n; i++) { len[i] = 0; if (used[i]) { len[i] = (uint8_t)(seen < short_ones ? k - 1 : k); seen++; } }
}
typedef struct { uint16_t len, dist; uint8_t alt; } tok;

/* Builds content and a stream: nblocks blocks of random type. Returns the stream length; *rawn the content length. */
static size_t make_stream(uint8_t *raw, size_t rawcap, size_t *rawn, uint8_t *out, size_t cap, int nblocks, int style) {
    bw w = {out, 0, cap, 0, 0}; size_t p = 0;
    tok *t = malloc(40000 * sizeof *t);
    for (int b = 0; b < nblocks; b++) {
        const int final = b == nblocks - 1, type = style == 3 ? 0 : (int)(rnd() % 8 == 0 ? 0 : 1 + rnd() % 2);
        put(&w, (uint32_t)final, 1); put(&w, (uint32_t)type, 2);
        if (type == 0) {
            uint32_t ln = rnd() % 5 == 0 ? 0 : rnd() % 3000;
            if (p + ln > rawcap) ln = 0;
            if (w.bc) put(&w, rnd() % 4 == 0 ? rnd() & ((1u << (8 - w.bc)) - 1) : 0, 8 - w.bc);   /* padding bits, sometimes not zero */
            put(&w, ln, 16); put(&w, ln ^ 0xFFFF, 16);
            for (uint32_t i = 0; i < ln; i++) { raw[p] = (uint8_t)(rnd() % 7 ? 'a' + rnd() % 4 : rnd()); put(&w, raw[p], 8); p++; }
            continue;
        }
        int nt = rnd() % 6 == 0 ? 0 : (int)(1 + rnd() % (style == 2 ? 20000 : 1500));
        uint8_t ul[288] = {0}, ud[30] = {0}; int n = 0;
        for (int i = 0; i < nt && p + 300 < rawcap; i++) {
            tok k = {0, 0, 0};
            if (p >= 4 && rnd() % 3) {
                uint32_t d = rnd() % 5 == 0 ? 1 + rnd() % 32768 : rnd() % 3 ? 1 + rnd() % 64 : 1 + rnd() % 4000;
                if (rnd() % 200 == 0) d = 32768;
                if (d > p) d = 1 + rnd() % (uint32_t)p;
                k.dist = (uint16_t)(d == 32768 ? 0 : d);
                k.len = (uint16_t)(rnd() % 20 == 0 ? 258 : rnd() % 4 ? 3 + rnd() % 8 : 3 + rnd() % 256);
                if (k.len == 258 && rnd() % 2) k.alt = 1;
                for (int j = 0; j < k.len; j++) { raw[p] = raw[p - d]; p++; }
                int li = 28; while (LB[li] > k.len) li--;
                if (k.alt) li = 27;
                int di = 29; while (DB[di] > d) di--;
                ul[257 + li] = 1; ud[di] = 1;
            } else { raw[p] = (uint8_t)(rnd() % 5 ? 'a' + rnd() % 6 : rnd()); ul[raw[p]] = 1; p++; }
            t[n++] = k;
        }
        ul[256] = 1;
        uint8_t ll[288], dl[30]; uint16_t lc[288], dc[30];
        if (type == 1) { for (int i = 0; i < 288; i++) ll[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; memset(dl, 5, 30); }
        else {
            int k = 0; uint8_t lens[320], cu[19] = {0}, cl[19]; uint16_t cc[19];
            uint8_t os[320], oe[320]; int no = 0;
            for (int i = 0; i < 286; i++) if (rnd() % 40 == 0) ul[i] = 1;   /* codes for unused symbols too */
            for (int i = 0; i < 286; i++) k += ul[i];
            if (k < 2) ul[0] = ul[1] = 1;
            k = 0; for (int i = 0; i < 30; i++) k += ud[i];
            if (k < 2) { ud[0] = 1; ud[1 + rnd() % 29] = 1; }
            balanced(ul, 286, ll); balanced(ud, 30, dl); ll[286] = ll[287] = 0;
            int hlit = 286, hdist = 30;
            if (rnd() % 2) { while (hlit > 257 && !ll[hlit - 1]) hlit--; while (hdist > 1 && !dl[hdist - 1]) hdist--; }
            memcpy(lens, ll, (size_t)hlit); memcpy(lens + hlit, dl, (size_t)hdist);
            for (int i = 0; i < hlit + hdist;) {   /* run-length operations chosen at random among the valid ones */
                int run = 1; while (i + run < hlit + hdist && lens[i + run] == lens[i]) run++;
                const int r = (int)(rnd() % 4);
                if (lens[i] == 0 && run >= 11 && r) { int c = 11 + (int)(rnd() % (uint32_t)(run - 10)); if (c > 138) c = 138; os[no] = 18; oe[no++] = (uint8_t)(c - 11); i += c; }
                else if (lens[i] == 0 && run >= 3 && r) { int c = 3 + (int)(rnd() % (uint32_t)(run - 2)); if (c > 10) c = 10; os[no] = 17; oe[no++] = (uint8_t)(c - 3); i += c; }
                else if (i > 0 && lens[i] == lens[i - 1] && run >= 3 && r) { int c = 3 + (int)(rnd() % (uint32_t)(run - 2)); if (c > 6) c = 6; os[no] = 16; oe[no++] = (uint8_t)(c - 3); i += c; }
                else { os[no] = lens[i]; oe[no++] = 0; i++; }
            }
            for (int i = 0; i < no; i++) cu[os[i]] = 1;
            k = 0; for (int i = 0; i < 19; i++) k += cu[i];
            if (k < 2) { cu[0] = 1; cu[18] = 1; }
            balanced(cu, 19, cl); codes(cl, 19, cc);
            int hclen = 19;
            if (rnd() % 2) while (hclen > 4 && !cl[ORD[hclen - 1]]) hclen--;
            put(&w, (uint32_t)hlit - 257, 5); put(&w, (uint32_t)hdist - 1, 5); put(&w, (uint32_t)hclen - 4, 4);
            for (int i = 0; i < hclen; i++) put(&w, cl[ORD[i]], 3);
            for (int i = 0; i < no; i++) { put(&w, cc[os[i]], cl[os[i]]); if (os[i] >= 16) put(&w, oe[i], os[i] == 16 ? 2 : os[i] == 17 ? 3 : 7); }
        }
        codes(ll, 288, lc); codes(dl, 30, dc);
        size_t q = p; for (int i = 0; i < n; i++) q -= t[i].len ? t[i].len : 1;
        for (int i = 0; i < n; i++) {
            if (!t[i].len) { put(&w, lc[raw[q]], ll[raw[q]]); q++; continue; }
            const uint32_t d = t[i].dist ? t[i].dist : 32768;
            int li = 28; while (LB[li] > t[i].len) li--;
            if (t[i].alt) li = 27;
            int di = 29; while (DB[di] > d) di--;
            put(&w, lc[257 + li], ll[257 + li]); put(&w, (uint32_t)t[i].len - LB[li], LE[li]);
            put(&w, dc[di], dl[di]); put(&w, d - DB[di], DE[di]);
            q += t[i].len;
        }
        put(&w, lc[256], ll[256]);
    }
    if (w.bc) put(&w, style == 1 ? rnd() & ((1u << (8 - w.bc)) - 1) : 0, 8 - w.bc);
    free(t);
    *rawn = p;
    return w.n;
}

static void roundtrip(const uint8_t *z, size_t zn, const uint8_t *want, size_t wantn, int zl, size_t maxdiff) {
    uint8_t *raw, *diff, *raw2, *diff2, *back; size_t rn, dn, used, rn2, dn2, used2, bn; krf_info inf;
    krf_opts o = {0, 1000000, 0};
    int e = zl ? kolmo_reflate_zlib_analyse(z, zn, &o, &raw, &rn, &diff, &dn, &used, &inf) : kolmo_reflate_analyse(z, zn, &o, &raw, &rn, &diff, &dn, &used, &inf);
    CHECK(e == KRF_OK);
    if (e) { printf("  analyse: %d (stream of %zu bytes, zlib %d)\n", e, zn, zl); return; }
    CHECK(used == zn); CHECK(rn == wantn && !memcmp(raw, want, wantn));
    if (maxdiff) CHECK(dn <= maxdiff);
    e = zl ? kolmo_reflate_zlib_rebuild(raw, rn, diff, dn, zn, &back, &bn) : kolmo_reflate_rebuild(raw, rn, diff, dn, zn, &back, &bn);
    CHECK(e == KRF_OK && bn == zn && !memcmp(back, z, zn));
    free(back);
    /* deterministic */
    e = zl ? kolmo_reflate_zlib_analyse(z, zn, &o, &raw2, &rn2, &diff2, &dn2, &used2, NULL) : kolmo_reflate_analyse(z, zn, &o, &raw2, &rn2, &diff2, &dn2, &used2, NULL);
    CHECK(e == KRF_OK && dn2 == dn && !memcmp(diff, diff2, dn));
    free(raw2); free(diff2);
    /* output bound */
    e = zl ? kolmo_reflate_zlib_rebuild(raw, rn, diff, dn, zn - 1, &back, &bn) : kolmo_reflate_rebuild(raw, rn, diff, dn, zn - 1, &back, &bn);
    CHECK(e == KRF_E_LIMIT || e == KRF_E_INVALID); CHECK(back == NULL);
    /* hostile diffs and raw bytes: any result, no out-of-bounds access */
    uint8_t *d2 = malloc(dn + 8), *r2 = malloc(rn + 8);
    for (int k = 0; k < 10; k++) {
        memcpy(d2, diff, dn); memcpy(r2, raw, rn);
        size_t dl = dn, rl = rn;
        switch (k % 5) {
        case 0: d2[rnd() % dn] ^= (uint8_t)(1u << (rnd() % 8)); break;
        case 1: dl = rnd() % dn; break;
        case 2: for (int j = 0; j < 4; j++) d2[rnd() % dn] = (uint8_t)rnd(); break;
        case 3: if (rn) r2[rnd() % rn] ^= (uint8_t)(1 + rnd() % 255); break;
        case 4: rl = rn ? rnd() % rn : 0; break;
        }
        back = NULL;
        e = zl ? kolmo_reflate_zlib_rebuild(r2, rl, d2, dl, zn + 64, &back, &bn) : kolmo_reflate_rebuild(r2, rl, d2, dl, zn + 64, &back, &bn);
        CHECK((e == KRF_OK) == (back != NULL));
        free(back);
    }
    free(d2); free(r2); free(raw); free(diff);
}

int main(void) {
    uint8_t *z = malloc(1 << 22), *raw = malloc(1 << 22); size_t zn, rn;
    /* 1. zlib's own streams: reconstructed, and nearly free (the diff is a header and a few coded bytes) */
    for (unsigned i = 0; i < sizeof ZHEX / sizeof *ZHEX; i++) {
        zn = unhex(ZHEX[i], z);
        roundtrip(z, zn, (const uint8_t *)TEXT, sizeof TEXT - 1, 1, 16);
        roundtrip(z + 2, zn - 6, (const uint8_t *)TEXT, sizeof TEXT - 1, 0, 12);
    }
    {   /* stored (level 0), the empty stream, a one-byte fixed block */
        const size_t n = sizeof TEXT - 1;
        z[0] = 1; z[1] = (uint8_t)n; z[2] = (uint8_t)(n >> 8); z[3] = (uint8_t)~n; z[4] = (uint8_t)~(n >> 8); memcpy(z + 5, TEXT, n);
        roundtrip(z, n + 5, (const uint8_t *)TEXT, n, 0, 12);
        static const uint8_t empty[] = {0x03, 0x00}, one[] = {0x4b, 0x04, 0x00};
        roundtrip(empty, 2, (const uint8_t *)"", 0, 0, 8);
        roundtrip(one, 3, (const uint8_t *)"a", 1, 0, 8);
    }
    /* 2. streams no reference encoder predicts */
    for (int i = 0; i < 12; i++) {
        const int style = i % 4;
        zn = make_stream(raw, 1 << 21, &rn, z, 1 << 22, 1 + (int)(rnd() % (i < 10 ? 5 : 30)), style);
        roundtrip(z, zn, raw, rn, 0, 0);
    }
    {   /* zlib wrapper around one of them, with a right and a wrong checksum */
        uint8_t *zz = malloc((1 << 21) + 16); uint32_t a = 1, b = 0;
        zn = make_stream(raw, 1 << 20, &rn, zz + 2, 1 << 21, 5, 0);
        for (size_t i = 0; i < rn; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
        zz[0] = 0x78; zz[1] = 0x9c; zz[2 + zn] = (uint8_t)(b >> 8); zz[3 + zn] = (uint8_t)b; zz[4 + zn] = (uint8_t)(a >> 8); zz[5 + zn] = (uint8_t)a;
        roundtrip(zz, zn + 6, raw, rn, 1, 0);
        zz[5 + zn] ^= 0x55;
        roundtrip(zz, zn + 6, raw, rn, 1, 0);
        free(zz);
    }
    {   /* the cost bound of the zlib wrapper holds for the wrapped diff against the whole zlib stream (Codex, #132): with
         * a wrong checksum the wrapper adds 7 bytes to the raw diff, so a bound the raw diff just meets must refuse */
        uint8_t *zz = malloc((1 << 21) + 16); uint32_t a = 1, b = 0;
        zn = make_stream(raw, 1 << 20, &rn, zz + 2, 1 << 21, 5, 0);
        for (size_t i = 0; i < rn; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
        zz[0] = 0x78; zz[1] = 0x9c; zz[2 + zn] = (uint8_t)(b >> 8); zz[3 + zn] = (uint8_t)b; zz[4 + zn] = (uint8_t)(a >> 8); zz[5 + zn] = (uint8_t)(a ^ 0x55);
        uint8_t *r, *d; size_t rl, dl, u; krf_opts o; memset(&o, 0, sizeof o);
        o.max_diff_permille = 1000000u; o.window_bits = 15;
        CHECK(kolmo_reflate_analyse(zz + 2, zn, &o, &r, &rl, &d, &dl, &u, NULL) == KRF_OK);
        const size_t rawd = dl, un = u; free(r); free(d);
        int found = 0, checked = 0;
        for (uint32_t p = 1; p < 1000 && rawd > 24; p++) {
            const uint64_t l0 = (uint64_t)un * p / 1000, l1 = (uint64_t)(un + 6) * p / 1000;
            const int raw_ok = rawd <= (l0 > 24 ? l0 : 24), wrap_ok = rawd + 7 <= (l1 > 24 ? l1 : 24);
            if (!raw_ok) continue;
            o.max_diff_permille = p; o.window_bits = 0;
            const int e = kolmo_reflate_zlib_analyse(zz, zn + 6, &o, &r, &rl, &d, &dl, &u, NULL);
            if (wrap_ok) { CHECK(e == KRF_OK && dl == rawd + 7 && dl <= (l1 > 24 ? l1 : 24)); if (!e) { free(r); free(d); } }
            else { CHECK(e == KRF_E_COST && !r && !d); found++; }
            if (++checked == 4) break;
        }
        CHECK(found > 0);
        printf("zlib wrapper cost bound: raw diff %zu of %zu bytes, %d bound(s) refused after wrapping\n", rawd, un, found);
        free(zz);
    }
    /* 3. the documented errors */
    {
        uint8_t *r, *d; size_t a, b, u; krf_opts o = {0, 0, 0};
        zn = unhex(ZHEX[1], z);
        CHECK(kolmo_reflate_analyse(z + 2, 20, NULL, &r, &a, &d, &b, &u, NULL) == KRF_E_INVALID && !r && !d);   /* truncated */
        CHECK(kolmo_reflate_analyse((const uint8_t *)"\x07", 1, NULL, &r, &a, &d, &b, &u, NULL) == KRF_E_INVALID);   /* block type 3 */
        CHECK(kolmo_reflate_analyse(z, 0, NULL, &r, &a, &d, &b, &u, NULL) == KRF_E_INVALID);
        CHECK(kolmo_reflate_zlib_analyse((const uint8_t *)"\x78\x9d" "xxxxxxxx", 10, NULL, &r, &a, &d, &b, &u, NULL) == KRF_E_INVALID);
        o.max_raw = 100;
        CHECK(kolmo_reflate_analyse(z + 2, zn - 6, &o, &r, &a, &d, &b, &u, NULL) == KRF_E_LIMIT && !r && !d);
        o.max_raw = 0; o.max_diff_permille = 1;   /* the cost bound: a random-choice stream cannot fit in 0.1% */
        zn = make_stream(raw, 1 << 20, &rn, z, 1 << 22, 4, 2);
        const int e = kolmo_reflate_analyse(z, zn, &o, &r, &a, &d, &b, &u, NULL);
        CHECK(e == KRF_E_COST && !r && !d);
        CHECK(kolmo_reflate_rebuild(raw, rn, (const uint8_t *)"", 0, 100, &r, &a) == KRF_E_INVALID);
        CHECK(kolmo_reflate_rebuild(NULL, 0, NULL, 0, 100, &r, &a) == KRF_E_INVALID);
    }
    free(z); free(raw);
    if (fails) { printf("test_kreflate: %d failure(s)\n", fails); return 1; }
    printf("test_kreflate: ok\n");
    return 0;
}
