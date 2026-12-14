/* SPDX-License-Identifier: Apache-2.0
 * Tiny executable specification. Generate rotations with a physical sentinel
 * and enumerate the image of the transform, without constructing LF links. */
#include "ksa/ksa.h"
#include "ksa/alternative/refine.h"
#include "kbwt/kbwt.h"
#include "compact.h"
#include "trial.h"
#ifdef AUDIT_PHASE3
#include "sort.h"
#include "chains.h"
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_N=7, WORDS=2187 };
static const uint8_t letters[3]={0,248,255};
static unsigned preimage[WORDS][MAX_N+1];

static void expand(unsigned id, unsigned n, uint8_t *t) {
    for (unsigned i=0;i<n;i++,id/=3) t[i]=letters[id%3];
}
static unsigned indexof(const uint8_t *t, unsigned n) {
    unsigned v=0;
    while (n) {
        uint8_t c=t[--n];
        assert(c==letters[0] || c==letters[1] || c==letters[2]);
        v=v*3+(c==letters[0]?0:c==letters[1]?1:2);
    }
    return v;
}

/* Rank each rotation by counting the rotations that strictly precede it.
 * One unique sentinel makes every pair of distinct rotations unequal. */
static unsigned matrix(const uint8_t *t,unsigned n,uint8_t *last,uint32_t *sa) {
    unsigned rows[MAX_N+1],primary=0;
    int symbols[MAX_N+1];
    for (unsigned i=0;i<n;i++) symbols[i]=t[i];
    symbols[n]=-1;
    for (unsigned i=0;i<=n;i++) {
        unsigned rank=0;
        for (unsigned j=0;j<=n;j++) if (i!=j) {
            unsigned k=0;
            while (symbols[(i+k)%(n+1)]==symbols[(j+k)%(n+1)]) k++;
            rank+=symbols[(j+k)%(n+1)]<symbols[(i+k)%(n+1)];
        }
        rows[rank]=i;
        if (i==0) primary=rank;
    }
    assert(primary>0 && rows[0]==n);
    unsigned q=0;
    for (unsigned r=0;r<=n;r++) {
        if (r) sa[r-1]=rows[r];
        if (rows[r]) last[q++]=t[rows[r]-1];
    }
    return primary;
}

int main(void) {
    unsigned images=0,pairs=0;
    assert(ksa_induced_bytes(N59_MAX)==144u<<20);
    assert(ksa_refine_bytes(N59_MAX)==512u<<20);
    assert(kbwt_inverse_bytes(N59_MAX)==512u<<20);
    assert(ksa_induced_bytes(UINT32_MAX)==SIZE_MAX);
    assert(ksa_refine_bytes(UINT32_MAX)==SIZE_MAX);
    size_t workspace=ksa_induced_bytes(MAX_N);
#ifdef AUDIT_PHASE3
    unsigned vectors=0,admitted=0;
    assert(p3_sort_bytes(N59_MAX)==528u<<20);
    assert(p3_chain_bytes(N59_MAX,16)==(512u<<20)+17u*1024);
    workspace=p3_chain_bytes(MAX_N,4);
#endif
    void *work=malloc(workspace);
    assert(work);
    for (unsigned n=1,count=3;n<=MAX_N;n++,count*=3) {
        uint8_t t[MAX_N],column[MAX_N],actual[MAX_N];
        uint32_t sa[MAX_N],sorted[MAX_N],p;
        memset(preimage,0,sizeof(preimage));
        for (unsigned i=0;i<count;i++) {
            expand(i,n,t);
            unsigned target=matrix(t,n,column,sa);
            unsigned *entry=&preimage[indexof(column,n)][target];
            assert(!*entry);
            *entry=i+1;
            assert(!ksa_induced(t,n,sorted,work,ksa_induced_bytes(n)));
            assert(!memcmp(sa,sorted,n*sizeof(*sa)));
            assert(!ksa_refine(t,n,sorted,work,ksa_refine_bytes(n)));
            assert(!memcmp(sa,sorted,n*sizeof(*sa)));
            assert(!kbwt_forward(t,n,sorted,actual,&p));
            assert(p==target && !memcmp(column,actual,n));
#ifdef AUDIT_PHASE3
            assert(!p3_sort(t,n,actual,&p,work,p3_sort_bytes(n)));
            assert(p==target && !memcmp(column,actual,n));
            for (unsigned step=1;step<=8;step*=2) {
                uint32_t samples[MAX_N];
                unsigned k=(n+step-1)/step;
                assert(!p3_rows(sa,n,step,samples,k));
                for (unsigned j=0;j<k;j++) assert(samples[j] && samples[j]<=n &&
                                                   sa[samples[j]-1]==j*step);
                memcpy(actual,column,n);
                assert(!p3_chain_inverse(NULL,4,actual,n,step,samples,k,actual,
                                         work,p3_chain_bytes(n,4)));
                assert(!memcmp(t,actual,n));
            }
#endif
            images++;
        }
        for (unsigned i=0;i<count;i++) {
            expand(i,n,column);
            for (p=1;p<=n;p++) {
                unsigned id=preimage[i][p];
                if (id) expand(id-1,n,t);
                int rc=kbwt_inverse_work(column,n,p,actual,work,4*n);
                assert(id ? (!rc && !memcmp(t,actual,n)) : rc!=0);
                memcpy(actual,column,n);
                rc=n59_invert(actual,n,p,work,4*n);
                assert(id ? (!rc && !memcmp(t,actual,n)) : rc!=0);
#ifdef AUDIT_PHASE3
                /* Exhaust every in-range auxiliary rank tuple for step 1.
                 * The rank tuple must follow from this matrix, not just
                 * produce a plausible decoded suffix at each position. */
                if (n<=4) {
                    if (id) assert(matrix(t,n,actual,sa)==p);
                    unsigned possibilities=1;
                    for (unsigned j=1;j<n;j++) possibilities*=n;
                    for (unsigned v=0;v<possibilities;v++) {
                        uint32_t tuple[MAX_N]={p};
                        int ok=id!=0;
                        unsigned value=v;
                        for (unsigned j=1;j<n;j++,value/=n) {
                            tuple[j]=1+value%n;
                            if (ok && sa[tuple[j]-1]!=j) ok=0;
                        }
                        rc=p3_chain_inverse(NULL,4,column,n,1,tuple,n,actual,work,
                                            p3_chain_bytes(n,4));
                        assert(ok ? (!rc && !memcmp(t,actual,n)) : rc!=0);
                        vectors++;
                        admitted+=ok;
                    }
                }
#endif
                pairs++;
            }
        }
    }
#ifdef AUDIT_PHASE3
    printf("%u sampled tuples, %u admitted\n",vectors,admitted);
#endif
    free(work);
    printf("%u distinct images, %u column/primary pairs, %u rejected per inverse\n",
           images,pairs,pairs-images);
    return 0;
}
