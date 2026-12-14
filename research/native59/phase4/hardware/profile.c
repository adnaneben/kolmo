/* SPDX-License-Identifier: Apache-2.0
 * Count operations implied by the frozen positions() loop on generated
 * one-group columns. No timing and no assumption about libc internals. */
#include "../../phase3/sort/sort.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { N=131072 };
static uint8_t raw[N], column[N];
int main(void) {
    size_t bytes = p3_sort_bytes(N);
    void *work = malloc(bytes);
    assert(work);
    puts("family\tbytes\truns\tsearch_prefix\tmove_prefix\tloads16\tstores16\tloads32\tstores32\tloads16_min32\tstores16_min32");
    for (unsigned f=0; f<5; ++f) {
        uint32_t x=319;
        for (unsigned i=0;i<N;++i) {
            x^=x<<13; x^=x>>17; x^=x<<5;
            raw[i]=(uint8_t)(f==0 ? x : f==1 ? x%28 : f==2 ? x%4 :
                             f==3 ? i : (i%128<118 ? "repeating record"[i%16] : x%10));
        }
        uint32_t primary;
        assert(!p3_sort(raw,N,column,&primary,work,bytes));
        uint8_t q[256];
        unsigned live=0, runs=0, search=0, move=0, reads[3]={0}, writes[3]={0};
        for (unsigned i=N; i--;) {
            uint8_t symbol=column[i];
            if (i && symbol==column[i-1]) continue;
            ++runs;
            uint8_t *p=memchr(q,symbol,live);
            unsigned rank=p ? (unsigned)(p-q) : live;
            search += rank+(p!=NULL);
            move += rank;
            for (unsigned b=0;b<3;++b) {
                unsigned width=b==1 ? 32 : 16;
                unsigned end=(rank/width+1)*width;
                int block=end<=live && (b!=2 || live>=32);
                reads[b]+=block ? end : rank+(p!=NULL);
                writes[b]+=block ? end : rank+1;
            }
            if (!p) ++live;
            memmove(q+1,q,rank);
            q[0]=symbol;
        }
        printf("%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\n",
               f,N,runs,search,move,reads[0],writes[0],reads[1],writes[1],reads[2],writes[2]);
    }
    free(work);
}
