/* SPDX-License-Identifier: Apache-2.0
 * Derived from Kolmo's native KSA induced sorter at 1c564ca7 (Nong,
 * Zhang and Chan, SA-IS). Reuse the destination for child cursors,
 * cache the root histogram and emit the BWT in the last reverse pass. */
#include "sort.h"
#include <string.h>

typedef struct {
    uint32_t n;
    const uint8_t *text;       /* root only */
    const uint32_t *names;     /* reduced levels only */
    uint8_t *types, *column;
    uint32_t *ends, *cursor;   /* root only */
    uint32_t step, *samples;
} level;

static inline uint32_t symbol(const level *t, uint32_t i)
{
    return t->text ? t->text[i] : t->names[i];
}

static inline unsigned small(const level *t, uint32_t i)
{
    return (t->types[i >> 3] >> (i & 7)) & 1u;
}

static inline int turn(const level *t, uint32_t i)
{
    return i && small(t,i) && !small(t,i-1);
}

/* One store per eight positions, including the short high group.
 * The last suffix is L even when its symbol is zero. Count L-to-S
 * turns now to know whether this level needs a second induction. */
static uint32_t classify(const level *t, uint32_t *freq)
{
    uint32_t right = 0, bits = 0, m = 0;
    unsigned was_s = 0;
    for (uint32_t i = t->n; i; ) {
        uint32_t left = symbol(t,--i);
        if (freq) ++freq[left];
        unsigned s = left < right || (left == right && was_s);
        m += was_s & (s ^ 1u);
        bits = (bits << 1) | s;
        if (!(i & 7)) t->types[i >> 3] = (uint8_t)bits;
        was_s = s;
        right = left;
    }
    return m;
}

/* Each reduced symbol is twice the first rank of its class, plus one
 * for repeated classes. Two repeated classes start at least two ranks
 * apart. At most n_root/4 cursor words fit, even in the first child.
 * memcpy keeps a caller's possibly unaligned byte column valid. */
static inline uint32_t read_cursor(const level *t, uint32_t k)
{
    uint32_t v;
    memcpy(&v,t->column + (k & ~3u),sizeof(v));
    return v;
}

static inline void write_cursor(const level *t, uint32_t k, uint32_t v)
{
    memcpy(t->column + (k & ~3u),&v,sizeof(v));
}

static void reset(const level *t, int tail)
{
    if (t->text) {
        if (tail) memcpy(t->cursor,t->ends,256 * sizeof(uint32_t));
        else {
            t->cursor[0] = 0;
            memcpy(t->cursor+1,t->ends,255 * sizeof(uint32_t));
        }
        return;
    }
    for (uint32_t i = 0; i < t->n; ++i) {
        uint32_t k = t->names[i];
        if (k & 1) write_cursor(t,k,k >> 1);
    }
    if (tail) for (uint32_t i = 0; i < t->n; ++i) {
        uint32_t k = t->names[i];
        if (k & 1) write_cursor(t,k,read_cursor(t,k)+1);
    }
}

static inline uint32_t slot(const level *t, uint32_t i, int tail)
{
    uint32_t k = symbol(t,i);
    if (t->text) return tail ? --t->cursor[k] : t->cursor[k]++;
    if (!(k & 1)) return k >> 1;
    uint32_t pos = read_cursor(t,k) - (unsigned)tail;
    write_cursor(t,k,pos + (unsigned)!tail);
    return pos;
}

/* At the final reverse scan each observed row is final. Inducing S
 * writes strictly to the left. Before the primary row a descending scan
 * uses output[j], and after observing it uses output[j+1]. */
static void sweep(const level *t, uint32_t *sa, uint32_t *primary)
{
    reset(t,0);
    sa[slot(t,t->n-1,0)] = t->n-1;
    for (uint32_t j = 0; j < t->n; ++j) {
        uint32_t i = sa[j]-1;
        if (i < t->n && !small(t,i)) sa[slot(t,i,0)] = i;
    }
    reset(t,1);
    if (primary) {
        uint32_t shift = 0;
        for (uint32_t j = t->n; j; ) {
            uint32_t x = sa[--j];
            if (t->samples && !(x&(t->step-1))) t->samples[x/t->step]=j+1;
            if (!x) {
                *primary = j+1;
                shift = 1;
                continue;
            }
            uint8_t c = t->text[x-1];
            t->column[j+shift] = c;
            if (small(t,x-1)) sa[--t->cursor[c]] = x-1;
        }
        t->column[0] = t->text[t->n-1];
    } else {
        for (uint32_t j = t->n; j; ) {
            uint32_t i = sa[--j]-1;
            if (i < t->n && small(t,i)) sa[slot(t,i,1)] = i;
        }
    }
}

/* Inclusive next-turn comparison. A final interval that reaches the
 * terminal symbol cannot tie a distinct interval. */
static int same(const level *t, uint32_t a, uint32_t b)
{
    for (;;) {
        if (symbol(t,a) != symbol(t,b) || small(t,a) != small(t,b)) return 0;
        if (++a == t->n || ++b == t->n) return 0;
        int at = turn(t,a), bt = turn(t,b);
        if (at || bt) return at && bt && symbol(t,a) == symbol(t,b);
    }
}

static void induce(level t, uint32_t *sa, uint32_t *primary)
{
    uint32_t m = classify(&t,t.ends);
    if (t.ends) for (unsigned i = 1; i < 256; ++i) t.ends[i] += t.ends[i-1];
    reset(&t,1);
    memset(sa,0xff,t.n * sizeof(*sa));
    if (!m) {
        sweep(&t,sa,primary);
        return;
    }
    for (uint32_t i = t.n-1; i; --i)
        if (turn(&t,i)) sa[slot(&t,i,1)] = i;
    sweep(&t,sa,NULL);

    uint32_t count = 0;
    for (uint32_t j = 0; j < t.n; ++j) {
        uint32_t x = sa[j];
        if (turn(&t,x)) sa[count++] = x;
    }
    uint32_t *sparse = sa+m;
    memset(sparse,0xff,(t.n/2)*sizeof(*sa));
    uint32_t tag = 0;
    int tied = 0;
    for (uint32_t i = 0; i < m; ++i) {
        if (i && same(&t,sa[i-1],sa[i])) {
            tied = 1;
            tag |= 1u;
            sparse[sa[i-1] >> 1] = tag;
        } else tag = 2*i;
        sparse[sa[i] >> 1] = tag;
    }
    if (tied) {
        /* 2m < n. Child text and child order occupy opposite ends
         * of the parent SA. Restore the shared type bits on return. */
        uint32_t *child = sa + t.n-m;
        uint32_t pos = m;
        for (uint32_t i = t.n/2; i; ) {
            uint32_t k = sparse[--i];
            if (k != UINT32_MAX) child[--pos] = k;
        }
        level sub = {m,NULL,child,t.types,t.column,NULL,NULL,0,NULL};
        induce(sub,sa,NULL);
        classify(&t,NULL);
        pos = 0;
        for (uint32_t i = 1; i < t.n; ++i)
            if (turn(&t,i)) child[pos++] = i;
        for (uint32_t i = 0; i < m; ++i) sa[i] = child[sa[i]];
    }
    memset(sa+m,0xff,(t.n-m)*sizeof(*sa));
    reset(&t,1);
    while (m) {
        uint32_t i = sa[--m];
        sa[m] = UINT32_MAX;
        sa[slot(&t,i,1)] = i;
    }
    sweep(&t,sa,primary);
}

size_t p3_sort_bytes(uint32_t n)
{
    if (n > (1u<<27)) return SIZE_MAX;
    return n < 2 ? 0 : 4u*n + (n+7u)/8u;
}

static int forward(const uint8_t *src,uint32_t n,uint8_t *column,
                   uint32_t *primary,void *work,size_t bytes,uint32_t step,uint32_t *rows)
{
    size_t need = p3_sort_bytes(n);
    if (!primary || (n && (!src || !column)) || need == SIZE_MAX ||
        bytes < need || (need && (!work || ((uintptr_t)work & 7u)))) return -1;
    *primary = n == 1;
    if (n < 2) {
        if (n) column[0] = src[0];
        return 0;
    }
    uint32_t ends[256] = {0}, cursor[256];
    level root = {n,src,NULL,(uint8_t *)work+4u*n,column,ends,cursor,step,rows};
    induce(root,work,primary);
    return *primary ? 0 : -1;
}

int p3_sort(const uint8_t *src,uint32_t n,uint8_t *column,
            uint32_t *primary,void *work,size_t bytes)
{
    return forward(src,n,column,primary,work,bytes,0,NULL);
}

int p3_sort_sampled(const uint8_t *src,uint32_t n,uint8_t *column,
                    uint32_t step,uint32_t *rows,size_t count,void *work,size_t bytes)
{
    if (n>(1u<<27) || !step || step>(1u<<27) || (step&(step-1)) ||
        count>256 || count!=(n+step-1)/step || (n && !rows)) return -1;
    if (!n) return 0;
    return forward(src,n,column,rows,work,bytes,step,rows);
}
