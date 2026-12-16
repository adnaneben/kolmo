/* SPDX-License-Identifier: Apache-2.0 */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include "exchange.h"
#include "../phase4f/route.h"
#include "../phase4f/safe.h"
#include "../phase4b/frame.h"
#include "indep.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#define REQUIRE(c) do { if(!(c)) { fprintf(stderr,"failed at line %d: %s\n",__LINE__,#c); exit(1); } } while(0)

static uint8_t *read_input(const char *path,size_t limit,size_t *size) {
    FILE *f=fopen(path,"rb");
    REQUIRE(f && !fseek(f,0,SEEK_END));
    long len=ftell(f);
    REQUIRE(len>=0 && (size_t)len<=limit && !fseek(f,0,SEEK_SET));
    *size=(size_t)len;
    uint8_t *p=malloc(*size+1);
    REQUIRE(p && fread(p,1,*size,f)==*size && !fclose(f));
    return p;
}
uint32_t kolmo_crc32c(uint32_t,const void *,size_t);
static void seal(uint8_t *v,size_t z) {
    uint32_t c=kolmo_crc32c(kolmo_crc32c(0,v,16),v+X4_HEADER,z-X4_HEADER);
    for(unsigned i=0;i<4;i++) v[16+i]=(uint8_t)(c>>(8*i));
}
static int number(const char *s,int lo,int hi) {
    char *end;
    long v=strtol(s,&end,10);
    REQUIRE(s!=end && !*end && v>=lo && v<=hi);
    return (int)v;
}
static void audit(const uint8_t *x,size_t n,int a,int t,const uint8_t *y,size_t z,uint8_t *r) {
    uint8_t *v=malloc(z+1);
    REQUIRE(v);
    size_t h=x4_encode_heap(x,n,a,t,z);
    v[z]=0xac;
    REQUIRE(h!=SIZE_MAX && x4_pack(x,n,v,z,a,t,h)==z && v[z]==0xac && !memcmp(y,v,z));
    if(h) REQUIRE(!x4_pack(x,n,v,z,a,t,h-1));
    v[z-1]=0xdc;
    REQUIRE(!x4_pack(x,n,v,z-1,a,t,SIZE_MAX) && v[z-1]==0xdc);
    REQUIRE(!x4_pack(x,n,v,z,7,t,SIZE_MAX) && !x4_pack(x,n,v,z,a,17,SIZE_MAX));
    REQUIRE(!x4_bound(X4_MAX+1) && !x4_pack(x,X4_MAX+1,v,z,a,t,SIZE_MAX));
    REQUIRE(x4_unpack(y,z-1,r,n,t,SIZE_MAX) && x4_unpack(y,z,r,n+1,t,SIZE_MAX));
    if(n) REQUIRE(x4_unpack(y,z,r,n-1,t,SIZE_MAX));
    memcpy(v,y,z);
    REQUIRE(x4_unpack(v,z+1,r,n,t,SIZE_MAX));
    for(size_t k=0;k<=X4_HEADER;k++) {
        size_t i=k==X4_HEADER?z-1:k;
        v[i]^=1;
        REQUIRE(x4_unpack(v,z,r,n,t,SIZE_MAX));
        v[i]^=1;
    }
    if(y[4]) {
        size_t offsets[]={4,20,24,32};
        for(size_t k=0;k<4;k++) {
            memcpy(v,y,z);
            if(!k) v[4]=y[4]==7?1:7;
            else v[offsets[k]]^=1;
            seal(v,z);
            REQUIRE(x4_unpack(v,z,r,n,t,SIZE_MAX));
        }
        memcpy(v,y,z);
        uint32_t short_len=(uint32_t)(z-1-X4_HEADER);
        /* One envelope per payload: every other tag, resealed, is refused. */
        for(unsigned tag=0;tag<=7;tag++) {
            if(tag==y[4]) continue;
            v[4]=(uint8_t)tag;
            seal(v,z);
            REQUIRE(x4_unpack(v,z,r,n,t,SIZE_MAX));
        }
        memcpy(v,y,z);
        for(unsigned k=0;k<4;k++) v[12+k]=(uint8_t)(short_len>>(k*8));
        seal(v,z-1);
        REQUIRE(x4_unpack(v,z-1,r,n,t,SIZE_MAX));
    }
    free(v);
}
int main(int argc,char **argv) {
#ifdef __APPLE__
    REQUIRE(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    REQUIRE(qos_class_self()==QOS_CLASS_BACKGROUND);
#endif
    REQUIRE(argc==5 || argc==6);
    int t=number(argv[2],1,16);
    REQUIRE(t>=1 && t<=16);
    size_t n,z=0,h=0;
    uint8_t *x=read_input(argv[3],X4_MAX,&n),*y,*r=malloc(n+1);
    REQUIRE(r);
    int decode=!strcmp(argv[1],"read");
    int safe=!strcmp(argv[1],"safe");
    int on=safe || !strcmp(argv[1],"on");
    int adaptive=on || !strcmp(argv[1],"off");
    struct f4_plan p={.reason=UINT32_MAX};
    if(adaptive) p=safe?f4_safe_plan(x,n,on):f4_plan(x,n,on);
    int a=decode?-2:adaptive?p.arm:number(argv[1],-1,6);
    if(decode) {
        y=read_input(argv[4],x4_bound(n),&z);
    } else {
        size_t cap=x4_preferred(n);
        y=malloc(cap+1);
        REQUIRE(y);
        y[cap]=0xad;
        h=x4_encode_heap(x,n,a,t,cap);
        REQUIRE(h!=SIZE_MAX);
        z=x4_pack(x,n,y,cap,a,t,h);
        REQUIRE(z>=X4_HEADER && z<=x4_bound(n) && y[cap]==0xad);
        REQUIRE(y[4]==x4_tag(a) || !y[4]);
        if(argc==6) {
            audit(x,n,a,t,y,z,r);
            size_t tight=x4_bound(n),budget=x4_encode_heap(x,n,a,t,tight);
            uint8_t *v=malloc(tight);
            REQUIRE(v && budget!=SIZE_MAX && x4_pack(x,n,v,tight,a,t,budget)==z);
            REQUIRE(!memcmp(v,y,z));
            if(budget) REQUIRE(!x4_pack(x,n,v,tight,a,t,budget-1));
            free(v);
        }
    }
    size_t d=x4_decode_heap(y,z,n,t);
    REQUIRE(d!=SIZE_MAX);
    if(d && argc==6) REQUIRE(x4_unpack(y,z,r,n,t,d-1));
    r[n]=0xbb;
    REQUIRE(!x4_unpack(y,z,r,n,t,d) && r[n]==0xbb && !memcmp(r,x,n));
    if(!decode) {
        FILE *f=fopen(argv[4],"wb");
        REQUIRE(f && fwrite(y,1,z,f)==z && !fclose(f));
    }
    printf("%016" PRIx64 " %d %d %zu %zu %zu %u %u %u\n",
           indep_fnv(x,n),a,(int)y[4]-1,z,h,d,p.reason,p.sample,p.probes);
    free(x); free(y); free(r);
    return 0;
}
