/* SPDX-License-Identifier: Apache-2.0 */
#include "pipeline.h"
#include "indep.h"
#include "filters.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#define REQUIRE(c) do { if (!(c)) {fprintf(stderr,"%s:%d %s\n",label,__LINE__,#c); exit(1);} } while (0)

typedef struct { const char *name; unsigned f,c,k; } Recipe;
static const Recipe recipes[]={
    {"plain_mixed",0,0,0},{"copies_rank2",1,2,0},{"copies_mixed",1,0,0},
    {"copies_fast",1,1,0},{"copies_ans",1,3,0},{"copies_raw",1,4,0},
    {"klzp_mixed",3,0,0},{"lanes_ans",2,6,0},{"lanes_mixed",2,0,0},
    {"auto_mixed",4,0,0},{"auto_fast",4,5,0},{"auto_16k",4,0,14},{"auto_64k",4,0,16},{"adaptive",4,7,0},{"sampled",4,0,0}
};
enum { NUMBER=sizeof recipes/sizeof *recipes };
static const char *label="input";
static size_t total[NUMBER+1],wins[NUMBER+1],losses[NUMBER+1];
static size_t raw,baseline,prior,rows;
static unsigned word(const uint8_t *p) {
    unsigned v=0;
    for (unsigned i=0;i<4;i++) v|=(unsigned)p[i]<<(i*8);
    return v;
}
static void score(unsigned i,size_t z,size_t ref) {
    total[i]+=z; wins[i]+=z<ref; losses[i]+=z>ref;
}
static void run(char *spec,uint64_t hash,size_t n,size_t ref,size_t old) {
    int count;
    label=spec;
    uint8_t *x=indep_make_input(spec,&count);
    REQUIRE(x && count>=0 && (size_t)count==n && indep_fnv(x,count)==hash);
    size_t a=p3_enc_bytes(n),b=p3_dec_bytes(n);
    size_t alloc=b>p3_sampled_dec_bytes(n)?b:p3_sampled_dec_bytes(n);
    void *work=malloc(a>alloc?a:alloc);
    uint8_t *frame=malloc(n+P3_HEADER),*out=malloc(n+9);
    REQUIRE(work && frame && out);
    size_t copy=p3_copies(x,n,out,work),best=n;
    unsigned period=p3_period(x,n),best_idx=NUMBER;
    printf("%s\t%016" PRIx64 "\t%zu\t%zu\t%zu\t%zu\t%u\t%zu\t%zu",spec,hash,n,ref,old,copy,period,a,b);
    printf("\t%zu\t%zu\t%zu",p3_auto_enc_bytes(n),p3_auto_dec_bytes(n),p3_sampled_dec_bytes(n));
    for (unsigned i=0;i<NUMBER;i++) {
        Recipe r=recipes[i];
        size_t z=0;
        size_t ae=r.f==4?p3_auto_enc_bytes(n):a;
        size_t ad=r.f==4?p3_auto_dec_bytes(n):b;
        REQUIRE(ae<=a && ad<=b);
        if (i==NUMBER-1) {
            ad=p3_sampled_dec_bytes(n);
            REQUIRE(!p3_pack_sampled(x,n,frame,n+P3_HEADER,&z,work,ae,r.c,r.k));
        } else REQUIRE(!p3_pack(x,n,frame,n+P3_HEADER,&z,work,ae,r.f,r.c,r.k));
        REQUIRE(z<=n+P3_HEADER && z>=P3_HEADER);
        memset(out,0xa5,n);
        REQUIRE(!p3_unpack(frame,z,out,n,work,ad) && !memcmp(out,x,n));
        printf("\t%zu\t%u\t%u\t%u",z,frame[2],frame[3],word(frame+8));
        if (z<best) { best=z; best_idx=i; }
        score(i,z<n?z:n,ref);
    }
    score(NUMBER,best,ref);
    printf("\t%s\t%zu\t%ld\n",best_idx<NUMBER?recipes[best_idx].name:"raw",best,(long)best-(long)ref);
    rows++; raw+=n; baseline+=ref; prior+=old;
    free(x); free(out); free(work); free(frame);
}
int main(void) {
    char spec[96];
    uint64_t hash;
    size_t n,ref,old;
    printf("input\tfnv\tn\tc18\tp2\tcopy_bytes\tperiod\tenc_arena\tdec_arena\tauto_enc\tauto_dec\tsampled_dec");
    for (unsigned i=0;i<NUMBER;i++)
        printf("\t%s\t%s_mode\t%s_log\t%s_m",recipes[i].name,recipes[i].name,recipes[i].name,recipes[i].name);
    puts("\twinner\tp3\tdelta");
    while (scanf("%95s %" SCNx64 " %zu %zu %zu",spec,&hash,&n,&ref,&old)==5)
        run(spec,hash,n,ref,old);
    label="totals";
    REQUIRE(feof(stdin) && rows==30 && baseline==517254 && prior==557664 && raw==1450060);
    fprintf(stderr,"Reference %zu  Phase 2 %zu\n",baseline,prior);
    for (unsigned i=0;i<=NUMBER;i++)
        fprintf(stderr,"%s %zu  %zuW/%zuL/%zuT\n",i<NUMBER?recipes[i].name:"best",total[i],wins[i],losses[i],rows-wins[i]-losses[i]);
    return 0;
}
