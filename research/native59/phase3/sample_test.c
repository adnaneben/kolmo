/* SPDX-License-Identifier: Apache-2.0 */
#include "pipeline.h"
#include "filters.h"
#include "model/model.h"
#include "sort/sort.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void exercise(kolmo_crew *crew,size_t n,int family) {
    size_t a=p3_auto_enc_bytes(n),b=p3_sampled_dec_bytes(n);
    uint8_t *x=malloc(n),*y=malloc(n+1),*frame=malloc(n+P3_HEADER),*e=malloc(a),*d=malloc(b);
    assert(x && y && frame && e && d && b<=p3_dec_bytes(n));
    uint32_t r=43;
    for (size_t i=0;i<n;i++) {
        r^=r<<13; r^=r>>17; r^=r<<5;
        x[i]=(uint8_t)(r&(family?15u:3u));
    }
    if (family==2) {
        /* Short enough for the automatic prefilter. Too long to sort
         * at the initial prefilter address, forcing overlapping relocation. */
        memcpy(x+n-16512,x,16512);
        size_t m=p3_copies(x,n,y,e);
        assert(m && m<=7*n/8 && a-(n+9)<m+p3_model_bytes());
    }
    size_t z,t;
    assert(!p3_pack_sampled(x,n,frame,n+P3_HEADER,&z,e,a,0,family==1?14:0));
    assert(frame[2]&128);
    if (family==2) assert((frame[2]&7)==1);
    uint8_t *other=malloc(z);
    assert(other && !p3_pack_sampled(x,n,other,z,&t,e,a,0,family==1?14:0));
    assert(t==z && !memcmp(frame,other,z));
    assert(p3_pack_sampled(x,n,other,z-1,&t,e,a,0,family==1?14:0));
    assert(p3_unpack(frame,z,y,n,d,b-1));
    y[n]=0xa5;
    for (int workers=1;workers<=16;workers++) {
        memset(y,0x55,n);
        assert(!p3_unpack_crew(frame,z,y,n,d,b,crew,workers));
        assert(!memcmp(x,y,n) && y[n]==0xa5);
    }
    memcpy(frame+P3_HEADER,frame+12,4);
    assert(p3_unpack_crew(frame,z,y,n,d,b,crew,16));
    free(x); free(y); free(frame); free(other); free(e); free(d);
}

static void large(kolmo_crew *crew) {
    /* 128 MiB all equal except the strictly greater final byte.
     * The suffix offsets are 0,1,...,n-1, primary is 1. */
    uint32_t n=P3_LIMIT,step=p3_row_step(n),rows[64];
    size_t bytes=p3_sort_bytes(n),count=p3_row_count(n,step);
    uint8_t *x=malloc(n),*col=malloc(n);
    void *w=malloc(bytes);
    assert(x && col && w && count==64 && bytes>=p3_chain_bytes(n,16));
    memset(x,7,n); x[n-1]=8;
    assert(!p3_sort_sampled(x,n,col,step,rows,count,w,bytes));
    for (uint32_t i=0;i<count;i++) assert(rows[i]==i*step+1);
    assert(col[0]==8 && !memcmp(col+1,x,n-1));
    assert(!p3_chain_inverse(crew,16,col,n,step,rows,count,col,w,bytes));
    assert(!memcmp(col,x,n));
    free(x); free(col); free(w);
    puts("128 MiB fused sort, 64 sampled rows and in-place T16 recovery passed");
}
int main(int argc,char **argv) {
    kolmo_crew *crew=kolmo_crew_create(16);
    assert(kolmo_crew_size(crew)==16);
    exercise(crew,4097,0);
    exercise(crew,65537,1);
    exercise(crew,131072,2);
    puts("sampled pipeline T1..16, complete and partial chunks, relocation and invalid samples passed");
    if (argc==2 && !strcmp(argv[1],"--large")) large(crew);
    kolmo_crew_destroy(crew);
}
