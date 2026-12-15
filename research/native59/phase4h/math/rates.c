/* Fit-only source metrics. Histories zero-extend at the beginning. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr,"rates.c %d: %s\n",__LINE__,#c); exit(1); } } while (0)
enum { MAX = 1 << 21, PREC = 4096, BUCKETS = 16 };
typedef unsigned char Byte;
typedef struct { uint32_t n, ones; double stop; } Node;
typedef struct {
    double bits[4], brier[4], masses[4][BUCKETS];
    double escape, wb, qbits;
    unsigned count[4][BUCKETS], misses;
} Scores;

static Node root[256], mid[16][256], fine[256][256];
static uint32_t h0[256], h1[65536], h2[1 << 24], distinct[256], last[1 << 18];
static uint32_t contexts[256];
extern size_t h4c_enc(const Byte *, size_t, Byte *, size_t);
extern int h4c_dec(const Byte *, size_t, Byte *, size_t);
static Byte in[MAX], wire[2*MAX+8], restored[MAX];
static uint64_t pos;
static uint32_t lo, hi = UINT32_MAX, pending, value;

static void emit(unsigned bit)
{
    CHECK(pos < sizeof(wire)*8);
    wire[pos/8] |= (Byte)(bit << (7-pos%8));
    ++pos;
}

static void output(unsigned bit)
{
    emit(bit);
    while (pending) { emit(!bit); --pending; }
}

static unsigned read_bit(size_t cap)
{
    CHECK(pos < cap);
    size_t i = (size_t)pos++;
    return (wire[i/8] >> (7-i%8)) & 1;
}

static unsigned quant(const Node *u)
{
    uint64_t a = (2*(uint64_t)u->ones+1) * (PREC/2) + (u->n+1)/2;
    unsigned v = (unsigned)(a/(u->n+1));
    return v ? (v == PREC ? PREC-1 : v) : 1;
}

/* Inclusive endpoint arithmetic code of the integer order-one KT model.
 * A complete 32-bit endpoint flush avoids relying on implicit zero padding. */
static uint32_t cut(unsigned q)
{
    return lo + (uint32_t)((((uint64_t)hi-lo+1)*(PREC-q)) >> 12);
}

static void arithmetic(unsigned q, unsigned bit, size_t read_cap)
{
    const uint32_t half = 1u << 31, quarter = 1u << 30;
    uint32_t m = cut(q);
    CHECK(lo < m && m <= hi);
    if (bit) lo = m;
    else hi = m-1;
    for (;;) {
        uint32_t shift;
        if (hi < half) shift = 0;
        else if (lo >= half) shift = half;
        else if (lo >= quarter && hi < 3*quarter) shift = quarter;
        else break;
        if (read_cap) value = 2*(value-shift)+read_bit(read_cap);
        else if (shift == quarter) ++pending;
        else output(shift != 0);
        lo = 2*(lo-shift);
        hi = 2*(hi-shift)+1;
    }
}

static void decode(size_t n, size_t end)
{
    pos = lo = 0;
    hi = UINT32_MAX;
    memset(fine, 0, sizeof(fine));
    for (unsigned j = 0; j < 32; ++j) value = value*2+read_bit(end);
    unsigned prev = 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned prefix = 1;
        while (prefix < 256) {
            Node *u = &fine[prev][prefix];
            unsigned q = quant(u), bit = value >= cut(q);
            CHECK(lo <= value && value <= hi);
            arithmetic(q, bit, end);
            ++u->n;
            u->ones += bit;
            prefix = 2*prefix+bit;
        }
        restored[i] = (Byte)prefix;
        prev = restored[i];
    }
    CHECK(value == lo && pos == end && !memcmp(restored, in, n));
}

static double kt(const Node *u) { return (u->ones+0.5)/(u->n+1); }
static double like(unsigned bit, double p) { return bit ? p : 1-p; }

static void update(Node *u, unsigned bit, double post)
{
    ++u->n;
    u->ones += bit;
    u->stop = (1+1022*post)/1024;
}

static void observe(Scores *s, unsigned bit, const double p[4], const double losses[4], double q)
{
    s->qbits += q;
    for (int j = 0; j < 4; ++j) {
        s->bits[j] += losses[j];
        double error = p[j]-bit;
        s->brier[j] += error*error;
        unsigned b = (unsigned)(p[j]*BUCKETS);
        CHECK(b < BUCKETS);
        s->masses[j][b] += error;
        ++s->count[j][b];
    }
}

static void score(size_t begin, size_t end, int train, Scores *s, Scores *warm)
{
    for (size_t i = begin; i < end; ++i) {
        unsigned prev = i ? in[i-1] : 0;
        unsigned v = in[i], pair = (prev<<8)|v;
        unsigned total = contexts[prev];
        unsigned d = distinct[prev], f = h1[pair];
        double loss;
        if (!f) {
            loss = log2(256-d)+(d ? log2((total+d)/(double)d) : 0);
            ++s->misses;
            s->escape += loss;
        } else loss = log2((total+(d == 256 ? 0 : d))/(double)f);
        s->wb += loss;
        if (train) {
            ++contexts[prev];
            ++h0[v];
            ++h1[pair];
            ++h2[((i >= 2 ? in[i-2] : 0u)<<16)|pair];
            distinct[prev] += !f;
        }
        unsigned prefix = 1;
        for (unsigned j = 8; j--;) {
            unsigned bit = (v >> j)&1;
            Node *a = &root[prefix], *b = &mid[prev>>4][prefix], *c = &fine[prev][prefix];
            double pa = kt(a), pb = kt(b), pc = kt(c);
            double wa = a->n ? a->stop : 0.5, wb = b->n ? b->stop : 0.5;
            double child = wb*pb+(1-wb)*pc;
            double mix = wa*pa+(1-wa)*child;
            double back = (c->n*pc+8*pa)/(c->n+8);
            double p[4] = {pa,pc,back,mix}, lossbits[4];
            for (int k = 0; k < 4; ++k) lossbits[k] = -log2(like(bit, p[k]));
            unsigned q = quant(c);
            double qloss = 12-log2(bit ? q : PREC-q);
            observe(s,bit,p,lossbits,qloss);
            if (train) {
                if (i < 256) observe(warm,bit,p,lossbits,qloss);
                arithmetic(q, bit, 0);
                update(a,bit,wa*like(bit,pa)/like(bit,mix));
                update(b,bit,wb*like(bit,pb)/like(bit,child));
                ++c->n;
                c->ones += bit;
            }
            prefix = 2*prefix+bit;
        }
    }
}

static void summary(const Scores *s, size_t n)
{
    for (int j = 0; j < 4; ++j) {
        double ece = 0;
        for (int b = 0; b < BUCKETS; ++b) ece += fabs(s->masses[j][b]);
        double den = n ? 8.0*n : 1;
        printf(",%.3f,%.7f,%.7f",s->bits[j],s->brier[j]/den,ece/den);
    }
    printf(",%.3f,%.3f,%u,%.3f",s->qbits,s->wb,s->misses,s->escape);
}

static void matches(size_t n)
{
    unsigned lengths[4] = {0}, distances[4] = {0}, capped = 0;
    for (size_t i = 0; i+4 <= n; ++i) {
        uint32_t key = 0;
        for (unsigned j = 0; j < 4; ++j) key = key*256+in[i+j];
        unsigned slot = (key*UINT32_C(2654435769)) >> 14;
        size_t old = last[slot];
        last[slot] = (uint32_t)(i+1);
        if (!old || memcmp(in+i,in+old-1,4)) continue;
        size_t d = i+1-old, k = 4;
        while (k < 256 && i+k < n && in[i+k] == in[i+k-d]) ++k;
        ++lengths[(k>=8)+(k>=32)+(k>=256)];
        ++distances[(d>16)+(d>256)+(d>65536)];
        capped += k == 256 && i+k < n;
    }
    for (int i = 0; i < 4; ++i) printf(",%u",lengths[i]);
    for (int i = 0; i < 4; ++i) printf(",%u",distances[i]);
    printf(",%u",capped);
}

int main(void)
{
    size_t n = fread(in,1,sizeof(in),stdin);
    CHECK(n < sizeof(in) && feof(stdin) && !ferror(stdin));
    Scores forward = {0}, held = {0}, warm = {0};
    score(0,n/2,1,&forward,&warm);
    score(n/2,n,0,&held,NULL);
    score(n/2,n,1,&forward,&warm);
    output(lo>>31);
    for (unsigned i = 31; i--;) emit((lo>>i)&1);
    size_t end = (size_t)pos;
    decode(n,end);
    uint32_t row[256] = {0}, row2[65536] = {0};
    for (size_t i = 0; i < n; ++i) {
        unsigned prev = i ? in[i-1] : 0, prev2 = i >= 2 ? in[i-2] : 0;
        ++row[prev];
        ++row2[prev2*256+prev];
    }
    double ent[3] = {0};
    for (size_t i = 0; i < n; ++i) {
        unsigned prev = i ? in[i-1] : 0, prev2 = i >= 2 ? in[i-2] : 0;
        unsigned pair = prev2*256+prev, v = in[i];
        ent[0] += log2(n/(double)h0[v]);
        ent[1] += log2(row[prev]/(double)h1[prev*256+v]);
        ent[2] += log2(row2[pair]/(double)h2[pair*256+v]);
    }
    printf("%zu,%.3f,%.3f,%.3f",n,ent[0],ent[1],ent[2]);
    summary(&forward,n);
    summary(&held,n-n/2);
    for (int j = 0; j < 4; ++j) printf(",%.3f",warm.bits[j]);
    matches(n);
    printf(",%zu,%zu\n",end,(end+7)/8);
    CHECK(fwrite(wire,1,(end+7)/8,stdout) == (end+7)/8);
    CHECK(fwrite(restored,1,n,stdout) == n);
    size_t z = h4c_enc(in,n,wire,2*n+4096 < sizeof(wire) ? 2*n+4096 : sizeof(wire));
    if (z) {
        CHECK(!h4c_dec(wire,z,restored,n) && !memcmp(in,restored,n));
        CHECK(fwrite(wire,1,z,stdout) == z);
    }
    return 0;
}
