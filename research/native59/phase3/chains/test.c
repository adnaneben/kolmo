/* SPDX-License-Identifier: Apache-2.0 */
#include "chains.h"
#include "kbwt/kbwt.h"
#include "ksa/ksa.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Independent exhaustive oracle. Rank all suffixes by pairwise byte
 * comparison including prefix ties, without the native sort or transform. */
static unsigned oracle(unsigned n,unsigned step,unsigned bits,unsigned combos) {
    uint8_t x[5],col[6]={0};
    unsigned order[5]={0},gap=0;
    for (unsigned i=0;i<n;i++) x[i]=(bits>>i)&1;
    for (unsigned i=0;i<n;i++) {
        unsigned rank=1;
        for (unsigned j=0;j<n;j++) {
            int cmp=memcmp(x+j,x+i,n-(j>i?j:i));
            rank+=cmp<0 || (!cmp && j>i);
        }
        order[i]=rank;
        if (!i) gap=rank;
        else col[rank]=x[i-1];
    }
    col[0]=x[n-1];
    unsigned mask=0,rows=0;
    for (unsigned i=0;i<n;i++) mask|=col[i+(i>=gap)]<<i;
    for (unsigned i=0;i<n;i+=step) rows=rows*n+(order[i]-1);
    return mask*combos+rows;
}

static void complete(void) {
    static unsigned truth[100000];
    uint8_t col[5],out[5];
    uint32_t rows[5];
    size_t checks=0;
    for (unsigned n=1;n<=5;n++) for (unsigned step=1;step<=8;step*=2) {
        unsigned count=(n+step-1)/step,combos=1;
        for (unsigned i=0;i<count;i++) combos*=n;
        size_t bytes=p3_chain_bytes(n,1);
        void *arena=malloc(bytes);
        assert(arena);
        memset(truth,0,sizeof truth);
        for (unsigned mask=0;mask<(1u<<n);mask++) {
            unsigned key=oracle(n,step,mask,combos);
            assert(!truth[key]);
            truth[key]=1+mask;
        }
        for (unsigned mask=0;mask<(1u<<n);mask++) {
            for (unsigned i=0;i<n;i++) col[i]=(mask>>i)&1;
            for (unsigned k=0;k<combos;k++) {
                unsigned code=k;
                for (unsigned i=count;i;i--) { rows[i-1]=1+code%n; code/=n; }
                unsigned expected=truth[mask*combos+k];
                int rc=p3_chain_inverse(NULL,1,col,n,step,rows,count,out,arena,bytes);
                assert(rc==(expected?0:-1));
                if (expected) for (unsigned i=0;i<n;i++)
                    assert(out[i]==(((expected-1)>>i)&1));
                checks++;
            }
        }
        free(arena);
    }
    printf("%zu exhaustive binary column and rank tuples passed\n",checks);
}

static void check(kolmo_crew *crew,int lanes,unsigned n,unsigned step,int family) {
    uint8_t *text=malloc(n),*col=malloc(n),*tmp=malloc(n+2);
    uint32_t *sa=malloc(4*n),rows[256],p;
    size_t count=p3_row_count(n,step),bytes=p3_chain_bytes(n,lanes);
    uint8_t *work=malloc(bytes+1);
    assert(text && col && tmp && sa && work);
    uint32_t x=221;
    for (unsigned i=0;i<n;i++) {
        x^=x<<13; x^=x>>17; x^=x<<5;
        text[i]=(uint8_t)(family==0?x:family==1?255:family==2?i%7:i!=0);
    }
    assert(!ksa_build(text,n,sa));
    assert(!kbwt_forward(text,n,sa,col,&p));
    assert(!p3_rows(sa,n,step,rows,count));
    assert(rows[0]==p);
    tmp[0]=tmp[n+1]=work[bytes]=19;
    for (int t=1;t<=lanes;t++) {
        size_t need=p3_chain_bytes(n,t);
        assert(!p3_chain_inverse(crew,t,col,n,step,rows,count,tmp+1,work,need));
        assert(!memcmp(text,tmp+1,n));
        memcpy(tmp+1,col,n);
        assert(!p3_chain_inverse(crew,t,tmp+1,n,step,rows,count,tmp+1,work,need));
        assert(!memcmp(text,tmp+1,n));
        assert(tmp[0]==19 && tmp[n+1]==19 && work[bytes]==19);
    }
    assert(p3_chain_inverse(crew,lanes,col,n,step,rows,count,tmp+1,work,bytes-1));
    assert(p3_chain_inverse(crew,lanes,col,n,step,rows,count,tmp+1,work+1,bytes));
    assert(p3_chain_inverse(crew,lanes,col,n,step,rows,count-1,tmp+1,work,bytes));
    if (count>1) {
        rows[count-1]=rows[0];
        assert(p3_chain_inverse(crew,lanes,col,n,step,rows,count,tmp+1,work,bytes));
    }
    rows[0]=0;
    assert(p3_chain_inverse(crew,lanes,col,n,step,rows,count,tmp+1,work,bytes));
    rows[0]=n+1;
    assert(p3_chain_inverse(crew,lanes,col,n,step,rows,count,tmp+1,work,bytes));
    free(work); free(sa); free(tmp); free(col); free(text);
}

/* The one-symbol block has suffixes in decreasing position order.
 * Check the 27-bit table layout without allocating an SA or sorting. */
static void large(kolmo_crew *crew,int lanes,unsigned n) {
    uint32_t rows[256],step=p3_row_step(n);
    size_t count=p3_row_count(n,step),bytes=p3_chain_bytes(n,lanes);
    void *work=malloc(bytes);
    uint8_t *block=malloc(n);
    assert(work && block);
    for (unsigned j=0;j<count;j++) rows[j]=n-j*step;
    memset(block,247,n);
    assert(!p3_chain_inverse(crew,lanes,block,n,step,rows,count,block,work,bytes));
    for (unsigned i=0;i<n;i++) assert(block[i]==247);
    free(block); free(work);
}

int main(int argc,char **argv) {
    assert(!p3_rows(NULL,0,1,NULL,0));
    assert(!p3_chain_inverse(NULL,1,NULL,0,1,NULL,0,NULL,NULL,0));
    assert(p3_row_count(91,3)==SIZE_MAX && p3_row_count(257,1)==SIZE_MAX);
    assert(p3_row_count(12,0)==SIZE_MAX);
    assert(p3_chain_bytes(1,0)==SIZE_MAX);
    assert(p3_chain_bytes((1u<<27)+1,1)==SIZE_MAX);
    assert(p3_chain_bytes(1u<<27,16)==(1u<<29)+17408);
    assert(p3_row_count(1u<<27,p3_row_step(1u<<27))==64);
    int parallel=argc>1 && !strcmp(argv[1],"--parallel");
    int lanes=parallel?16:1;
    kolmo_crew *crew=kolmo_crew_create(lanes);
    assert(kolmo_crew_size(crew)==lanes);
    complete();
    check(crew,lanes,1,1,0);
    check(crew,lanes,255,1,0);
    check(crew,lanes,256,1,1);
    for (int f=0;f<4;f++) {
        check(crew,lanes,4096,64,f);
        check(crew,lanes,4097,32,f);
    }
    if (argc>2 && !strcmp(argv[2],"--large")) {
        large(crew,lanes,(1u<<24)+1);
        large(crew,lanes,1u<<27);
        puts("wide inverse at 16 MiB + 1 and 128 MiB passed");
    }
    kolmo_crew_destroy(crew);
    printf("sampled inverse T1..T%d, in place and disjoint passed\n",lanes);
}
