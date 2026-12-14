/* SPDX-License-Identifier: Apache-2.0
 * Experimental forward BWT derived from Kolmo's own Phase 3 SA-IS
 * (Nong, Zhang and Chan). Link this file in place of phase3/sort/sort.c.
 * A row carries its predecessor direction when placed. Keep a packed
 * turn set only for initial seeding and the substring length pass. */
#include "../../phase3/sort/sort.h"
#include <string.h>

#define PRED_S UINT32_C(0x80000000)
#define TURN   UINT32_C(0x40000000)
#define INDEX  UINT32_C(0x3fffffff)

typedef struct {
    uint32_t n;
    const uint8_t *text;
    const uint32_t *names;
    uint8_t *turns, *column;
    uint32_t *ends, *cursor;
    uint32_t step, *samples;
    int large;              /* any reduced class with at least 64 rows */
} level;

static inline uint32_t symbol(const level *t, uint32_t i)
{
    return t->text ? t->text[i] : t->names[i];
}

/* Each bit i identifies the TURN at i+1. The implicit terminal is
 * smaller than all real symbols. Even a final zero has type L. */
static uint32_t classify(const level *t)
{
    uint32_t right = 0, bits = 0, m = 0, was_s = 0;
    for (uint32_t i = t->n; i; ) {
        uint32_t left = symbol(t,--i);
        if (t->ends) ++t->ends[left];
        unsigned s = (left < right) | ((left == right) & was_s);
        unsigned turn = was_s > s;
        m += turn;
        bits = (bits << 1) | turn;
        if (!(i & 7)) t->turns[i >> 3] = (uint8_t)bits;
        was_s = s;
        right = left;
    }
    return m;
}

/* Dense turns can force a child to overwrite its parent's bitset.
 * Rebuild only the ordinal-to-source map in that case. */
static void rebuild(const level *t, uint32_t *child, uint32_t m)
{
    uint32_t right = 0, was_s = 0;
    for (uint32_t i = t->n; i; ) {
        uint32_t left = symbol(t,--i);
        unsigned s = (left < right) | ((left == right) & was_s);
        if (was_s > s) child[--m] = i+1;
        was_s = s;
        right = left;
    }
}

/* A reduced symbol stores its first rank in the high 26 bits and
 * min(multiplicity-1,63) below. Every repeated class at rank r owns
 * cursor word floor(r/2), disjoint because starts differ by >= 2.
 * A class of size >= 64 can also use the next word for its full count.
 * The column need not be aligned. */
enum { SEED=1, FORWARD=2, BACKWARD=3 };

static inline uint32_t read_cursor(const level *t, uint32_t offset)
{
    uint32_t v;
    memcpy(&v,t->column + offset,sizeof(v));
    return v;
}

static inline void write_cursor(const level *t, uint32_t offset, uint32_t v)
{
    memcpy(t->column + offset,&v,sizeof(v));
}

/* Only the active recursion level may use column storage. Initialise
 * once per induction, rather than scanning all names at each reset. */
static void prepare(const level *t)
{
    if (t->text) return;
    memset(t->column,0,4*(t->n/2));
    if (t->large) for (uint32_t i = 0; i < t->n; ++i) {
        uint32_t k = t->names[i];
        if ((k & 63) == 63) {
            uint32_t offset = 4*((k >> 7)+1);
            write_cursor(t,offset,read_cursor(t,offset)+1);
        }
    }
}

static void reset(const level *t, int tail)
{
    if (!t->text) return;
    if (tail) memcpy(t->cursor,t->ends,256 * sizeof(uint32_t));
    else {
        t->cursor[0] = 0;
        memcpy(t->cursor+1,t->ends,255 * sizeof(uint32_t));
    }
}

static inline uint32_t slot(const level *t, uint32_t k, unsigned phase)
{
    const unsigned tail = phase != FORWARD;
    if (t->text) return tail ? --t->cursor[k] : t->cursor[k]++;
    uint32_t start = k >> 6, short_count = k & 63;
    if (!short_count) return start;
    uint32_t offset = 4*(start >> 1);
    uint32_t entry = read_cursor(t,offset), pos = entry >> 2;
    if ((entry & 3) != phase) {
        pos = start;
        if (tail) pos += short_count == 63 ? read_cursor(t,offset+4) : short_count+1;
    }
    pos -= tail;
    write_cursor(t,offset,((pos + !tail) << 2) | phase);
    return pos;
}

/* Place an L suffix. Equality with its predecessor propagates L.
 * Zero encodes both empty and suffix zero during the forward sweep.
 * Neither induces a predecessor and all holes fill on the way back. */
static inline void place_l(const level *t, uint32_t *sa, uint32_t i)
{
    uint32_t k = symbol(t,i);
    unsigned s = i && symbol(t,i-1) < k;
    sa[slot(t,k,FORWARD)] = i | (s ? PRED_S : 0);
}

static inline void place_s(const level *t, uint32_t *sa, uint32_t i)
{
    uint32_t k = symbol(t,i);
    /* Predecessor L iff strictly larger. If present this is a turn. */
    uint32_t mark = i ? (symbol(t,i-1) > k ? TURN : PRED_S) : 0;
    sa[slot(t,k,BACKWARD)] = i | mark;
}

/* First induction discards all but turn offsets, packed at the right.
 * On second induction a child produces an SA and the root emits BWT. */
static void sweep(const level *t, uint32_t *sa, int first, uint32_t *primary)
{
    const uint32_t n = t->n;
    reset(t,0);
    place_l(t,sa,n-1);
    for (uint32_t j = 0; j < n; ++j) {
        uint32_t x = sa[j];
        if (x-1 < n) place_l(t,sa,x-1);
    }
    reset(t,1);
    if (first) {
        uint32_t dest = n;
        for (uint32_t j = n; j; ) {
            uint32_t word = sa[--j], x = word & INDEX;
            if (word & PRED_S) place_s(t,sa,x-1);
            if (word & TURN) sa[--dest] = x;
        }
    } else if (primary) {
        uint32_t shift = 0;
        for (uint32_t j = n; j; ) {
            uint32_t word = sa[--j], x = word & INDEX;
            if (t->samples && !(x&(t->step-1))) t->samples[x/t->step]=j+1;
            if (!x) {
                *primary = j+1;
                shift = 1;
                continue;
            }
            t->column[j+shift] = t->text[x-1];
            if (word & PRED_S) place_s(t,sa,x-1);
        }
        t->column[0] = t->text[n-1];
    } else {
        for (uint32_t j = n; j; ) {
            uint32_t word = sa[--j], x = word & INDEX;
            sa[j] = x;
            if (word & PRED_S) place_s(t,sa,x-1);
        }
    }
}

/* Enumerate turns descending. Before induction they seed the tails.
 * Afterwards they index non-overlapping sparse length slots. During
 * expansion the same walk recovers the ordinal-to-source map. */
enum { SCATTER, LENGTHS, EXPAND };
static void visit(const level *t, uint32_t *sa, unsigned mode, uint32_t m)
{
    uint32_t end = t->n;
    for (uint32_t b = (t->n+7)/8; b; ) {
        unsigned bits = t->turns[--b];
        while (bits) {
#if defined(__GNUC__) || defined(__clang__)
            unsigned p = (unsigned)(sizeof(unsigned)*8-1) - (unsigned)__builtin_clz(bits);
#else
            unsigned p = 0;
            for (unsigned v = bits; v >>= 1;) ++p;
#endif
            bits ^= 1u << p;
            uint32_t i = 8*b+p+1;
            if (mode == SCATTER) sa[slot(t,symbol(t,i),SEED)] = i;
            else if (mode == EXPAND) sa[--m] = i;
            else {
                sa[i >> 1] = end == t->n ? UINT32_MAX : end-i+1;
                end = i;
            }
        }
    }
}

/* The endpoint at the next turn has known type S. Matching symbols
 * through that endpoint therefore imply equal types all the way back.
 * The terminal interval is unique. Compare each class to its first
 * member, then write the common rank/multiplicity just once per turn. */
static int name_turns(const level *t, uint32_t *sparse, const uint32_t *order,
                      uint32_t m, int *large)
{
    int tied = 0;
    for (uint32_t i = 0; i < m; ) {
        uint32_t first = order[i], len = sparse[first>>1], end = i+1;
        while (end < m && len != UINT32_MAX) {
            uint32_t x = order[end];
            if (len != sparse[x>>1]) break;
            if (t->text ? memcmp(t->text+x,t->text+first,len)
                        : memcmp(t->names+x,t->names+first,len*sizeof(uint32_t))) break;
            ++end;
        }
        uint32_t extra = end-i-1;
        tied |= extra != 0;
        *large |= extra >= 63;
        uint32_t tag = (i << 6) | (extra >= 63 ? 63 : extra);
        do sparse[order[i++]>>1] = tag; while (i < end);
    }
    return tied;
}

#ifdef P4_SORT_AUDIT
/* Test-only structural counters. No production dependency. */
extern void p4_sort_audit(uint32_t n, uint32_t m, int reduced, int large);
#endif

static void induce(level t, uint32_t *sa, uint32_t *primary)
{
    uint32_t m = classify(&t);
#ifdef P4_SORT_AUDIT
    p4_sort_audit(t.n,m,t.names != NULL,t.large);
#endif
    if (t.ends) for (unsigned i = 1; i < 256; ++i) t.ends[i] += t.ends[i-1];
    prepare(&t);
    memset(sa,0,t.n * sizeof(*sa));
    if (m) {
        reset(&t,1);
        visit(&t,sa,SCATTER,m);
    }
    if (m < 2) {
        sweep(&t,sa,0,primary);
        return;
    }
    sweep(&t,sa,1,NULL);
    uint32_t *child = sa + t.n-m;
    memset(sa,0xff,(t.n/2)*sizeof(*sa));
    visit(&t,sa,LENGTHS,m);
    int large = 0;
    if (name_turns(&t,sa,child,m,&large)) {
        uint32_t pos = 0;
        for (uint32_t i = 0; i < t.n/2; ++i)
            if (sa[i] != UINT32_MAX) child[pos++] = sa[i];
        /* A length-m child uses at most 2m column bytes for cursors.
         * Borrow the next ceil(m/8) bytes if they fit in this level's
         * prefix. Any grandchild uses only the first m bytes, or
         * borrows this child's bitset. No ancestor state is touched. */
        int keep = t.n - 2*m >= (m+7)/8;
        uint8_t *bits = keep ? t.column + 2*m : t.turns;
        level sub = {m,NULL,child,bits,t.column,NULL,NULL,0,NULL,large};
        induce(sub,sa,NULL);
        if (keep) visit(&t,child,EXPAND,m);
        else rebuild(&t,child,m);
        for (uint32_t i = 0; i < m; ++i) sa[i] = child[sa[i]];
    } else {
        memcpy(sa,child,m*sizeof(*sa));
    }
    prepare(&t);
    memset(sa+m,0,(t.n-m)*sizeof(*sa));
    reset(&t,1);
    while (m) {
        uint32_t i = sa[--m];
        sa[m] = 0;
        sa[slot(&t,symbol(&t,i),SEED)] = i;
    }
    sweep(&t,sa,0,primary);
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
    level root = {n,src,NULL,(uint8_t *)work+4u*n,column,ends,cursor,step,rows,0};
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
