/* SPDX-License-Identifier: Apache-2.0
 * Adapt the probabilities once per decision. During writing only, keep
 * separate actual intervals for the reusable and local predictors.
 */
typedef struct {
    Word lo, hi, code;
    const Byte *src;
    Byte *dst;
    size_t pos, limit;
    int bad;
} Range;

static void transfer(Range *r, unsigned c) {
    if (r->pos == r->limit) {
        r->bad = 1;
        return;
    }
    if (r->src) r->code = (r->code << 8) | r->src[r->pos++];
    else r->dst[r->pos++] = (Byte)c;
}

static unsigned decision(Range *r, unsigned p0, unsigned bit) {
    Word cut = r->lo + (Word)(((uint64_t)(r->hi - r->lo) * p0) >> 12);
    if (r->src) bit = r->code > cut;
    if (!bit) r->hi = cut;
    else r->lo = cut+1;
    while ((r->lo ^ r->hi) < (1u<<24)) {
        transfer(r,r->lo >> 24);
        r->lo <<= 8;
        r->hi = (r->hi << 8) | 255;
    }
    return bit;
}

typedef struct { Byte k[2]; } Pair;
typedef struct {
    Pair levels[2][130][256];
    Byte list[256], past[256];
    unsigned seen, prev_rank, prev_len, avg_rank, avg_len;
    unsigned axis, a, b, mode;
    Range r[2];
} Model;

static unsigned predict(Pair *x, unsigned seed, unsigned strength) {
    return ((x->k[0] << 12) + strength * seed) /
           (x->k[0] + x->k[1] + strength);
}

static void observe(Pair *x, unsigned bit) {
    if (++x->k[bit] == 128) {
        x->k[0] >>= 1;
        x->k[1] >>= 1;
    }
}

static unsigned price(Model *m, unsigned k, unsigned val) {
    Pair (*rows)[256] = m->levels[m->axis];
    Pair *u = rows[0]+k, *v = rows[m->a]+k;
    Pair *w = rows[m->b]+k, *l = rows[129]+k;
    unsigned p = predict(u,2048,1);
    p = predict(v,p,12);
    p = predict(w,p,20);
    unsigned q = predict(l,p,12);
#ifdef H4B_TRIAL
    size_t before0 = m->r[0].pos, before1 = m->r[1].pos;
#endif
    if (m->mode != 1) val = decision(m->r,p ? p : 1,val);
    if (m->mode != 0) val = decision(m->r+1,q ? q : 1,val);
#ifdef H4B_TRIAL
    if (m->mode == 2) {
        unsigned type = m->axis ? 2 : (k >= 176);
        tally(type,p,val,0,m->r[0].pos-before0);
        tally(type,q,val,1,m->r[1].pos-before1);
    }
#endif
    observe(u,val);
    observe(v,val);
    observe(w,val);
    observe(l,val);
    return val;
}

/* Positive truncated binary magnitude code. Rank has at most seven suffix
 * bits. Long lengths share rows by bit position after exponent six. */
static unsigned number(Model *m, unsigned val, unsigned bound, unsigned *exponent) {
    unsigned j = 0;
    while ((2u << j) <= bound &&
           price(m,j,val >= (2u << j))) ++j;
    *exponent = j < 7 ? j : 7;
    unsigned base = 24 + ((j < 7) ? 1u << j : 128u);
    unsigned head = 1;
    for (unsigned t = j; t--;) {
        unsigned k = base + (j < 7 ? head : t);
        head <<= 1;
        if (((head+1) << t) <= bound)
            head |= price(m,k,(val >> t) & 1);
    }
    return head;
}

static int run(Model *m, Byte *data, unsigned *at, unsigned n, int writing) {
    unsigned rank = 0, len = 1, i = *at, re = 0, le = 0;
    Byte c = 0;
    if (writing) {
        c = data[i];
        while (rank < m->seen && m->list[rank] != c) ++rank;
        while (i+len < n && data[i+len] == c) ++len;
    }
    m->axis = 0;
    m->a = 1 + m->prev_rank*8 + m->prev_len;
    m->b = 65 + (m->avg_rank >> 3)*8 + (m->avg_len >> 3);
    if (m->seen)
        rank = number(m,rank,m->seen < 256 ? m->seen : 255,&re);
    if (rank == m->seen) {
        unsigned x = 0;
        for (unsigned k = 8; k--;)
            x = 2*x + price(m,176+k,(c >> k) & 1);
        c = (Byte)x;
        if (memchr(m->list,c,m->seen)) return 0;
        ++m->seen;
    } else c = m->list[rank];
    memmove(m->list+1,m->list,rank);
    m->list[0] = c;
    m->axis = 1;
    m->a = 1 + m->prev_len*8 + re;
    m->b = 65 + m->past[c]*8 + (m->avg_len >> 3);
    len = number(m,len,n-i,&le);
    m->past[c] = m->prev_len = le;
    m->prev_rank = re;
    m->avg_len += le - (m->avg_len >> 3);
    m->avg_rank += re - (m->avg_rank >> 3);
    if (!writing) memset(data+i,c,len);
    *at = i+len;
    return 1;
}

static void start(Model *m, unsigned mode) {
    m->mode = mode;
    for (int a = 0; a < 2; ++a)
        memset(m->levels[a][129],0,sizeof m->levels[a][129]);
}

/* Encoded size is monotone in each stream's emitted bytes. Dropping an
 * overflowing stream cannot affect the price or state of the other. */
static size_t pack(Byte *data, unsigned n, Byte *dest, Byte *alt, Model *m) {
    unsigned pos = 0;
    size_t size = 0;
    memset(m,0,sizeof *m);
    while (pos < n) {
        if (size+5 >= n) return 0;
        size_t room = n-2-size;
        start(m,2);
        m->r[0] = (Range){.hi=UINT32_MAX,.dst=dest+size+1,.limit=room};
        m->r[1] = (Range){.hi=UINT32_MAX,.dst=alt,.limit=room};
        for (unsigned count = 0; pos < n && count < SPAN; ++count) {
            if (!run(m,data,&pos,n,1) || (m->r[0].bad && m->r[1].bad)) return 0;
        }
        for (unsigned j = 0; j < 2; ++j) {
            Range *r = m->r+j;
            for (unsigned k = 4; k--;) transfer(r,r->lo >> (8*k));
        }
        unsigned pick = m->r[1].pos < m->r[0].pos ||
                        (m->r[0].bad && !m->r[1].bad);
#ifdef H4B_TRIAL
        if (fixed >= 0) pick = (unsigned)fixed;
        record(pos,m->r[0].pos,m->r[1].pos,m->r[0].bad,m->r[1].bad,pick);
#endif
        if (m->r[pick].bad) return 0;
        dest[size++] = (Byte)pick;
        if (pick) memcpy(dest+size,alt,m->r[pick].pos);
        size += m->r[pick].pos;
    }
    return size;
}

static size_t unpack(Byte *data, unsigned n, const Byte *src, size_t z, Model *m) {
    unsigned pos = 0;
    size_t used = 0;
    memset(m,0,sizeof *m);
    while (pos < n) {
        if (z-used < 5) return 0;
        unsigned mode = src[used++];
        if (mode > 1) return 0;
        start(m,mode);
        Range *r = m->r+mode;
        *r = (Range){.hi=UINT32_MAX,.src=src+used,.limit=z-used};
        for (int j = 0; j < 4; ++j) transfer(r,0);
        for (unsigned count = 0; pos < n && count < SPAN; ++count)
            if (!run(m,data,&pos,n,0) || r->bad) return 0;
        if (r->code != r->lo) return 0;
        used += r->pos;
    }
    return used;
}
