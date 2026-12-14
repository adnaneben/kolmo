/* SPDX-License-Identifier: Apache-2.0 */
#include "queue.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t state=93;
static unsigned next(void) {
    state^=state<<13; state^=state>>17; state^=state<<5;
    return state;
}

int main(void) {
    unsigned checks=0;
    for (unsigned n=0;n<=256;++n) {
        uint8_t perm[256];
        for (unsigned i=0;i<256;++i) perm[i]=(uint8_t)i;
        for (unsigned i=255;i;--i) {
            unsigned j=next()%(i+1);
            uint8_t tmp=perm[i];
            perm[i]=perm[j];
            perm[j]=tmp;
        }
        for (unsigned x=0;x<256;++x) {
            uint8_t *found=memchr(perm,x,n);
            unsigned pos=found?(unsigned)(found-perm):n;
            unsigned len=n+!found, offset=next()%64+1;
            uint8_t *q=malloc(offset+len);
            assert(q);
            q[offset-1]=99;
            memcpy(q+offset,perm,n);
            unsigned live=n;
            unsigned rank=p4_promote(q+offset,(uint8_t)x,&live);
            assert(rank==(found?pos:0) && len==live);
            assert(q[offset-1]==99 && q[offset]==x);
            assert(!memcmp(q+offset+1,perm,pos));
            if (found) assert(!memcmp(q+offset+pos+1,perm+pos+1,n-pos-1));
            free(q);
            ++checks;
        }
    }
    printf("%s %u queue comparisons passed\n",P4_QUEUE_NAME,checks);
}
