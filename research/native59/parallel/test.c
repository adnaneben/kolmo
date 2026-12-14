/* SPDX-License-Identifier: Apache-2.0 */
#include "forward.h"
#include "kbwt/kbwt.h"
#include "ksa/ksa.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define VERIFY(expr) do { if (!(expr)) { fprintf(stderr,"line %d: %s\n",__LINE__,#expr); exit(1); } } while (0)
enum { N=65537 };
static uint8_t src[N], out[N+2], ref[N], restored[N];
static uint32_t sa[N];

static void check(kolmo_crew *crew, uint32_t n)
{
    uint32_t primary, actual;
    VERIFY(!ksa_build(src,n,sa));
    VERIFY(!kbwt_forward(src,n,sa,ref,&primary));
    for (int t=1; t<=16; ++t) {
        memset(out, 0xab, n+2);
        actual = UINT32_MAX;
        VERIFY(!n59_forward(crew,t,src,n,sa,out+1,&actual));
        VERIFY(actual == primary && !memcmp(out+1,ref,n));
        VERIFY(out[0] == 0xab && out[n+1] == 0xab);
    }
    VERIFY(!kbwt_inverse(out+1,n,actual,restored));
    VERIFY(!memcmp(src,restored,n));
}

int main(void)
{
    kolmo_crew *crew = kolmo_crew_create(16);
    VERIFY(kolmo_crew_size(crew)==16);
    uint32_t x = 23;
    for (uint32_t i=0; i<N; ++i) {
        x ^= x<<13; x ^= x>>17; x ^= x<<5;
        src[i]=(uint8_t)x;
    }
    check(crew,0);
    check(crew,1);
    check(crew,N-2);
    check(crew,N-1);
    check(crew,N);
    memset(src,42,N);
    check(crew,N);                      /* zero last */
    src[0]=0;
    check(crew,N);                      /* zero first */
    /* The only non-42 byte is terminal zero. Among otherwise identical
     * prefixes it orders suffixes by increasing length. */
    memset(src,42,N);
    src[N-1]=0;
    check(crew,N);
    for (uint32_t i=0;i<N;i++) src[i]=(uint8_t)(i%7);
    check(crew,N);

    /* Engineered valid suffixes with the primary exactly at a 4-way
     * worker boundary and just before it. */
    for (uint32_t k=N/4-1; k<=N/4; ++k) {
        memset(src,200,N);
        memset(src+1,0,k);
        src[0]=100;
        check(crew,N);
        VERIFY(sa[k]==0);
    }
    uint32_t p;
    VERIFY(!n59_forward(NULL,16,src,N,sa,out,&p) && p==N/4+1);
    VERIFY(!n59_forward(crew,999,src,N,sa,out,&p) && p==N/4+1);
    VERIFY(n59_forward(crew,4,NULL,N,sa,out,&p));
    VERIFY(n59_forward(crew,4,src,N,sa,out,NULL));
    for (uint32_t i=0;i<N;i++) sa[i]=1;
    VERIFY(n59_forward(crew,16,src,N,sa,out,&p));  /* absent */
    sa[0]=sa[15]=0;
    VERIFY(n59_forward(crew,16,src,N,sa,out,&p));  /* same vector */
    sa[15]=1; sa[N-1]=0;
    VERIFY(n59_forward(crew,16,src,N,sa,out,&p));  /* separate slices */
    sa[N-1]=N;
    VERIFY(n59_forward(crew,16,src,N,sa,out,&p));  /* tail */
    sa[N-1]=1; sa[100]=UINT32_MAX;
    VERIFY(n59_forward(crew,16,src,N,sa,out,&p));  /* vector */
    kolmo_crew_destroy(crew);
    puts("parallel KBWT forward: 11 inputs x T1..T16 match scalar, edge checks passed");
    return 0;
}
