/* SPDX-License-Identifier: Apache-2.0
 * Induce suffix order with an implicit smallest terminal. Reduced text
 * and its suffixes share opposite ends of the caller's output. */
#include "transform.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *bytes;
    const int32_t *ids;
    uint8_t *types;
    int n,alphabet;
    int32_t *count, *cursor;
} Level;

static inline int symbol(const Level *s,int i) {
    return s->bytes ? s->bytes[i] : s->ids[i];
}
static inline int small(const Level *s,int i) {
    return (s->types[i>>3]>>(i&7))&1;
}
static inline int boundary(const Level *s,int i) {
    return i>0 && small(s,i) && !small(s,i-1);
}
static void buckets(Level *s,int end) {
    int k=0;
    for(int c=0;c<s->alphabet;c++) {
        s->cursor[c]=k+(end?s->count[c]:0);
        k+=s->count[c];
    }
}
/* Empty slots are -1. Induction reads a suffix only after its final
 * predecessor of the same type sorts in the direction of the scan. */
static void induce(Level *s,int32_t *order) {
    buckets(s,0);
    int last=s->n-1;
    order[s->cursor[symbol(s,last)]++]=last;
    for(int j=0;j<s->n;j++) {
        int p=order[j]-1;
        if(p>=0 && !small(s,p)) order[s->cursor[symbol(s,p)]++]=p;
    }
    buckets(s,1);
    for(int j=s->n;j--;) {
        int p=order[j]-1;
        if(p>=0 && small(s,p)) order[--s->cursor[symbol(s,p)]]=p;
    }
}
static int same(const Level *s,int x,int y) {
    for(int d=0;x+d<s->n && y+d<s->n;d++) {
        if(symbol(s,x+d)!=symbol(s,y+d) || small(s,x+d)!=small(s,y+d)) return 0;
        if(d && (boundary(s,x+d)||boundary(s,y+d)))
            return boundary(s,x+d) && boundary(s,y+d);
    }
    return 0; /* distinct starts cannot reach the terminal simultaneously */
}
static int sort_level(Level s,int32_t *order) {
    int n=s.n;
    if(n<=1) { if(n) order[0]=0; return 0; }
    s.types=calloc(((size_t)n+7)/8,1);
    s.count=calloc((size_t)s.alphabet,2*sizeof(int32_t));
    int result=-2;
    if(!s.types || !s.count) goto done;
    s.cursor=s.count+s.alphabet;
    int next=-1,kind=0;
    for(int i=n;i--;) {
        int x=symbol(&s,i);
        s.count[x]++;
        if(x!=next) kind=x<next;
        s.types[i>>3]|=(uint8_t)(kind<<(i&7));
        next=x;
    }
    memset(order,0xff,(size_t)n*sizeof *order);
    buckets(&s,1);
    int m=0;
    for(int i=n-1;i>0;i--) if(boundary(&s,i)) {
        order[--s.cursor[symbol(&s,i)]]=i;
        m++;
    }
    induce(&s,order);
    if(m>1) {
        int k=0;
        for(int i=0;i<n;i++) if(boundary(&s,order[i])) order[k++]=order[i];
        if(k!=m) { result=-1; goto done; }
        /* Adjacent boundary positions differ by at least two. Consequently
         * floor(p/2) is unique. A backwards compaction cannot clobber
         * any unread name, even at the maximum density. */
        int classes=0;
        for(int j=0;j<m;j++) {
            if(!j || !same(&s,order[j-1],order[j])) classes++;
            order[m+order[j]/2]=classes-1;
        }
        if(classes<m) {
            int32_t *ids=order+n-m;
            k=m;
            for(int i=n-1;i>0;i--) if(boundary(&s,i)) ids[--k]=order[m+i/2];
            int rc=sort_level((Level){.ids=ids,.n=m,.alphabet=classes},order);
            if(rc) { result=rc; goto done; }
            for(int i=1;i<n;i++) if(boundary(&s,i)) ids[k++]=i;
            for(int j=0;j<m;j++) order[j]=ids[order[j]];
        }
        memset(order+m,0xff,(size_t)(n-m)*sizeof *order);
        buckets(&s,1);
        for(int j=m;j--;) {
            int p=order[j];
            order[j]=-1;
            order[--s.cursor[symbol(&s,p)]]=p;
        }
        induce(&s,order);
    }
    result=0;
done:
    free(s.types);
    free(s.count);
    return result;
}
int b4_sa(const uint8_t *src,int32_t *a,int n,int threads) {
    (void)threads;
    if(!a || !src || n<0 || n>B4_MAX) return -1;
    return sort_level((Level){.bytes=src,.n=n,.alphabet=256},a);
}
int b4_forward(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,int32_t *rows,int threads) {
    if(!out || !rows || step<2 || (step&(step-1))) return -1;
    int rc=b4_sa(src,a,n,threads);
    if(rc) return rc;
    if(!n) { rows[0]=0; return 0; }
    uint8_t *dest=out==src?(uint8_t *)a:out;
    uint8_t last=src[n-1];
    int j=1;
    for(int i=0;i<n;i++) {
        int p=a[i];
        if(!(p&(step-1))) rows[p/step]=i+1;
        if(p) dest[j++]=src[p-1];
    }
    dest[0]=last;
    if(out==src) memcpy(out,dest,(size_t)n);
    return 0;
}
