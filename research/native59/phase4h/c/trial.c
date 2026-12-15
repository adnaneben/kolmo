/* Local differential harness. stdin is one generated file. Length-prefixed
 * stdout is a test transport only and is never counted as compressed data. */
#include "entropy.c"
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "trial.c %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static void record(const void *p, size_t n)
{
    Byte len[4];
    put32(len, (uint32_t)n);
    CHECK(fwrite(len, 1, 4, stdout) == 4 && fwrite(p, 1, n, stdout) == n);
}

static void unchanged(const Byte *p, size_t n)
{
    for (size_t i = 0; i < n; ++i) CHECK(p[i] == 0xab);
}

static void attempt(const Byte *src, size_t n, unsigned bits, unsigned lanes)
{
    size_t cap = 2*n + 4096;
    Byte *wire = malloc(cap), *alt = malloc(cap), *dst = malloc(n);
    CHECK(wire && alt && dst);
    size_t z = encode(src, n, wire, cap, bits, lanes, 1);
    CHECK(z && z < cap);
    CHECK(!h4c_dec(wire, z, dst, n) && !memcmp(src, dst, n));
    memset(dst, 0xab, n);
    CHECK(h4c_dec(wire, z-1, dst, n));
    unchanged(dst, n);
    wire[z] = 0;
    CHECK(h4c_dec(wire, z+1, dst, n));
    unchanged(dst, n);
    CHECK(h4c_dec(wire, z, dst, n-1));
    unchanged(dst, n);
    memset(alt, 0xab, cap);
    CHECK(!encode(src, n, alt, z-1, bits, lanes, 1));
    unchanged(alt, cap);
    CHECK(encode(src, n, alt, z, bits, lanes, 1) == z && !memcmp(alt, wire, z));
    unchanged(alt+z, cap-z);
    if (bits == 12 && lanes == 4) {
        memset(alt, 0xab, cap);
        size_t expect = z < n ? z : 0;
        CHECK(h4c_enc(src, n, alt, cap) == expect && !memcmp(alt, wire, expect));
        unchanged(alt+expect, cap-expect);
    }
    record(wire, z);
    free(wire);
    free(alt);
    free(dst);
}

/* Same normalized headers for range/Huffman controls. A pooled tag table
 * absorbs three contexts. A run-free trace splits long hits into singletons. */
static void model(const Event *events, size_t k, size_t n, int pool, int single)
{
    Histogram h = {0};
    Model m = {0};
    Byte b[HEADER_MAX];
    Byte ctx = 0;
    for (size_t i = 0; i < k; ++i) {
        Event e = events[i];
        CHECK(ctx == e.ctx);
        if (single && e.tag >= HIT) {
            unsigned run = (1u << (e.tag - HIT)) + e.arg;
            ++h.count[ctx][HIT];
            h.count[2][HIT] += run-1;
        } else {
            ++h.count[pool ? 0 : ctx][e.tag];
            if (e.tag == 0) ++h.count[LITERAL][e.arg];
        }
        ctx = after(e.tag);
    }
    normalize(&h, &m, 12);
    record(b, header(b, &m, 12, 1, n));
}

int main(void)
{
    const size_t max = 1 << 17;
    Byte *raw = malloc(max);
    CHECK(raw);
    size_t n = fread(raw, 1, max, stdin);
    CHECK(n && n < max && feof(stdin) && !ferror(stdin));
    Predictor *p = calloc(1, sizeof(*p));
    Event *events = malloc(n * sizeof(*events));
    Histogram h = {0};
    CHECK(p && events);
    size_t k = trace(raw, n, p, events, &h);
    Byte *frozen = malloc(3*k);
    CHECK(frozen);
    for (size_t i = 0; i < k; ++i) {
        frozen[3*i] = events[i].tag;
        frozen[3*i+1] = (Byte)events[i].arg;
        frozen[3*i+2] = (Byte)(events[i].arg >> 8);
    }
    record(frozen, 3*k);
    model(events, k, n, 1, 0);
    model(events, k, n, 0, 1);
    free(p);
    free(events);
    free(frozen);
    for (unsigned lanes = 1; lanes <= 8; lanes *= 2) attempt(raw, n, 12, lanes);
    attempt(raw, n, 10, 4);
    attempt(raw, n, 14, 4);
    free(raw);
    return ferror(stdout) ? 1 : 0;
}
