/* H4C1. Original research code for Kolmo, independent of production codecs.
 * All lengths externally bounded. Input and output are disjoint. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
    LIMIT = 1 << 28, BASE = 1 << 23, MAX_BITS = 14, LITERAL = 3,
    HIT = 5, NTAG = HIT + 16, HEADER_MAX = 1024
};
typedef unsigned char Byte;
typedef struct {
    uint64_t history;
    Byte one[256], two[65536], four[131072], eight[262144];
} Predictor;

typedef struct {
    uint16_t arg;  /* raw byte, zero, or run minus its leading power of two */
    Byte tag, ctx;
} Event;
_Static_assert(sizeof(Event) == 4, "expected 32-bit event");

typedef struct { uint32_t count[4][256]; } Histogram;
typedef struct { uint16_t freq[4][256], start[4][256]; } Model;

static size_t h8(uint64_t r) { return (r * UINT64_C(11400714819323198485)) >> 46; }
static size_t h4(uint64_t r) { return ((uint32_t)r * UINT64_C(11400714819323198485)) >> 47; }

static Byte rank_of(const Predictor *p, Byte x)
{
    uint64_t r = p->history;
    if (p->eight[h8(r)] == x) return HIT;
    if (p->four[h4(r)] == x) return 4;
    if (p->two[(uint16_t)r] == x) return 3;
    if (p->one[(Byte)r] == x) return 2;
    return (Byte)r == x ? 1 : 0;
}

static void learn(Predictor *p, Byte x)
{
    uint64_t r = p->history;
    p->eight[h8(r)] = p->four[h4(r)] = p->two[(uint16_t)r] = p->one[(Byte)r] = x;
    p->history = (r << 8) | x;
}

static Byte after(Byte tag) { return tag >= HIT ? 2 : tag != 0; }

static size_t trace(const Byte *src, size_t n, Predictor *p, Event *t, Histogram *h)
{
    Byte ctx = 0;
    size_t k = 0;
    for (size_t i = 0; i < n;) {
        Byte x = src[i++], tag = rank_of(p, x);
        learn(p, x);
        uint16_t arg = 0;
        if (tag == HIT) {
            unsigned run = 1;
            while (run < 65535 && i < n && p->eight[h8(p->history)] == src[i]) {
                learn(p, src[i++]);
                ++run;
            }
            unsigned power = 1;
            while (2 * power <= run) { ++tag; power *= 2; }
            arg = (uint16_t)(run - power);
        } else if (tag == 0) {
            ++h->count[LITERAL][x];
            arg = x;
        }
        t[k++] = (Event){arg, tag, ctx};
        ++h->count[ctx][tag];
        ctx = after(tag);
    }
    return k;
}

/* Pin sub-slot probabilities to one, then round cumulative boundaries. */
static void normalize(const Histogram *h, Model *m, unsigned bits)
{
    for (unsigned c = 0; c < 4; ++c) {
        const uint32_t *a = h->count[c];
        uint32_t total = 0, slots = 1u << bits;
        for (unsigned s = 0; s < 256; ++s) total += a[s];
        for (;;) {
            uint32_t before = slots;
            for (unsigned s = 0; s < 256; ++s) {
                if (a[s] && !m->freq[c][s] && (uint64_t)a[s] * slots < total) {
                    m->freq[c][s] = 1;
                    --slots;
                    total -= a[s];
                }
            }
            if (before == slots) break;
        }
        uint32_t prev = 0, sum = 0, pos = 0;
        for (unsigned s = 0; s < 256; ++s) {
            m->start[c][s] = (uint16_t)pos;
            if (a[s] && !m->freq[c][s]) {
                sum += a[s];
                uint32_t end = (uint32_t)(((uint64_t)sum * slots + total / 2) / total);
                m->freq[c][s] = (uint16_t)(end - prev);
                prev = end;
            }
            pos += m->freq[c][s];
        }
    }
}

static void put32(Byte *b, uint32_t v)
{
    for (unsigned j = 0; j < 4; ++j) b[j] = (Byte)(v >> (8 * j));
}

static uint32_t get32(const Byte *b)
{
    uint32_t v = 0;
    for (unsigned j = 0; j < 4; ++j) v |= (uint32_t)b[j] << (8 * j);
    return v;
}

static size_t header(Byte *b, const Model *m, unsigned bits, unsigned lanes, size_t n)
{
    memcpy(b, "H4C1", 4);
    b[4] = (Byte)bits;
    b[5] = (Byte)lanes;
    put32(b + 6, (uint32_t)n);
    size_t j = 10;
    for (unsigned c = 0; c < 4; ++c) {
        unsigned count = 0;
        for (unsigned s = 0; s < 256; ++s) count += m->freq[c][s] != 0;
        b[j++] = (Byte)count;
        b[j++] = (Byte)(count >> 8);
        for (unsigned s = 0; s < 256; ++s) {
            unsigned f = m->freq[c][s];
            if (f) {
                b[j++] = (Byte)s;
                if (--count) {
                    if (f >= 128) b[j++] = (Byte)(128 | (f & 127));
                    b[j++] = (Byte)(f >= 128 ? f >> 7 : f);
                }
            }
        }
    }
    return j;
}

/* Push in reverse order. Two octets or fewer per transition since bits<=15. */
static void push(Byte **end, uint32_t *state, unsigned start, unsigned f, unsigned bits)
{
    uint32_t x = *state;
    while (x >= (uint32_t)f << (31 - bits)) {
        *--(*end) = (Byte)x;
        x >>= 8;
    }
    *state = ((x / f) << bits) + start + x % f;
}

/* Every reverse step frees one 4-byte event before emitting <=4 octets.
 * Thus the payload grows in the tape itself without overwriting unread events.
 * Private trials may retain expansion for exact diagnostics. */
static size_t encode(const Byte *src, size_t n, Byte *dst, size_t cap,
                     unsigned bits, unsigned lanes, int keep_expansion)
{
    if (!src || !dst || !n || n > LIMIT || !cap) return 0;
    Event *t = malloc(n * sizeof(*t));
    Predictor *p = calloc(1, sizeof(*p));
    if (!t || !p) { free(p); free(t); return 0; }
    Histogram h = {0};
    size_t k = trace(src, n, p, t, &h);
    free(p);
    Model m = {0};
    normalize(&h, &m, bits);
    Byte b[HEADER_MAX];
    size_t j = header(b, &m, bits, lanes, n);
    Byte *end = (Byte *)t + n * sizeof(*t), *cursor = end;
    uint32_t state[8];
    for (unsigned l = 0; l < lanes; ++l) state[l] = BASE;
    while (k) {
        Event e = t[--k];
        uint32_t *x = &state[k & (lanes - 1)];
        if (e.tag == 0) {
            push(&cursor, x, m.start[LITERAL][e.arg], m.freq[LITERAL][e.arg], bits);
        } else if (e.tag > HIT) {
            push(&cursor, x, e.arg, 1, e.tag - HIT);
        }
        push(&cursor, x, m.start[e.ctx][e.tag], m.freq[e.ctx][e.tag], bits);
    }
    for (unsigned l = 0; l < lanes; ++l, j += 4) put32(b + j, state[l]);
    size_t z = j + (size_t)(end - cursor);
    if (z <= cap && (keep_expansion || z < n)) {
        memcpy(dst, b, j);
        memcpy(dst + j, cursor, z - j);
    } else z = 0;
    free(t);
    return z;
}

size_t h4c_enc(const Byte *src, size_t n, Byte *dst, size_t cap)
{
    return encode(src, n, dst, cap, 12, 4, 0);
}

typedef struct {
    Model m;
    uint32_t state[8];
    unsigned bits, lanes;
    Byte present[4], lut[4][1 << MAX_BITS];
    const Byte *next, *end;
} Reader;

static int parse(Reader *r, const Byte *b, size_t z, size_t n)
{
    if (z < 10 || memcmp(b, "H4C1", 4) || get32(b + 6) != n) return 0;
    unsigned bits = r->bits = b[4], lanes = r->lanes = b[5];
    if (bits < 10 || bits > MAX_BITS || !lanes || lanes > 8 || (lanes & (lanes - 1))) return 0;
    size_t j = 10;
    for (unsigned c = 0; c < 4; ++c) {
        if (z - j < 2) return 0;
        unsigned count = b[j] + 256u * b[j + 1];
        j += 2;
        unsigned width = c == LITERAL ? 256 : NTAG;
        if (count > width) return 0;
        r->present[c] = count != 0;
        unsigned pos = 0, min = 0;
        for (unsigned i = 0; i < count; ++i) {
            if (j == z) return 0;
            unsigned s = b[j++];
            if (s < min || s >= width) return 0;
            min = s + 1;
            unsigned f = (1u << bits) - pos;
            if (i + 1 < count) {
                if (j == z) return 0;
                f = b[j++];
                if (f >= 128) {
                    if (j == z || !b[j] || b[j] >= 128) return 0;
                    f = (f & 127) + 128u * b[j++];
                }
                if (!f || f >= (1u << bits) - pos) return 0;
            }
            memset(&r->lut[c][pos], (int)s, f);
            r->m.freq[c][s] = (uint16_t)f;
            r->m.start[c][s] = (uint16_t)pos;
            pos += f;
        }
    }
    if (z - j < lanes * 4) return 0;
    for (unsigned l = 0; l < lanes; ++l, j += 4) {
        r->state[l] = get32(b + j);
        if (r->state[l] < BASE || r->state[l] >= (1u << 31)) return 0;
    }
    r->next = b + j;
    r->end = b + z;
    return 1;
}

static int pull(Reader *r, uint32_t *x, unsigned c, unsigned extra, unsigned *value)
{
    unsigned bits = extra ? extra : r->bits;
    unsigned slot = *x & ((1u << bits) - 1);
    *x >>= bits;
    if (extra) {
        *value = slot;
    } else {
        if (!r->present[c]) return 0;
        unsigned s = *value = r->lut[c][slot];
        *x = *x * r->m.freq[c][s] + (slot - r->m.start[c][s]);
    }
    while (*x < BASE) {
        if (r->next == r->end) return 0;
        *x = (*x << 8) | *r->next++;
    }
    return 1;
}

static int restore(Reader *r, Predictor *p, Byte *buf, size_t n)
{
    unsigned ctx = 0, lane = 0, prev_run = 0;
    for (size_t i = 0; i < n;) {
        uint32_t *x = &r->state[lane];
        unsigned tag, val;
        if (!pull(r, x, ctx, 0, &tag)) return 0;
        if (tag >= HIT) {
            if (prev_run && prev_run < 65535) return 0;
            unsigned bits = tag - HIT;
            val = 0;
            if (bits && !pull(r, x, 0, bits, &val)) return 0;
            prev_run = (1u << bits) + val;
            if (prev_run > n - i) return 0;
            for (unsigned j = 0; j < prev_run; ++j) {
                buf[i] = p->eight[h8(p->history)];
                learn(p, buf[i++]);
            }
        } else {
            prev_run = 0;
            uint64_t u = p->history;
            switch (tag) {
            case 0: if (!pull(r, x, LITERAL, 0, &val)) return 0; break;
            case 1: val = (Byte)u; break;
            case 2: val = p->one[(Byte)u]; break;
            case 3: val = p->two[(uint16_t)u]; break;
            default: val = p->four[h4(u)]; break;
            }
            if (rank_of(p, (Byte)val) != tag) return 0;
            buf[i++] = (Byte)val;
            learn(p, (Byte)val);
        }
        ctx = after((Byte)tag);
        lane = (lane + 1) & (r->lanes - 1);
    }
    for (unsigned l = 0; l < r->lanes; ++l) if (r->state[l] != BASE) return 0;
    return r->next == r->end;
}

int h4c_dec(const Byte *src, size_t z, Byte *out, size_t n)
{
    if (!out || !src || !n || n > LIMIT || z > 4 * n + HEADER_MAX) return 1;
    Reader r;
    if (!parse(&r, src, z, n)) return 1;
    Predictor *p = calloc(1, sizeof(*p));
    Byte *buf = malloc(n);
    int ok = p && buf && restore(&r, p, buf, n);
    if (ok) memcpy(out, buf, n);
    free(buf);
    free(p);
    return !ok;
}
