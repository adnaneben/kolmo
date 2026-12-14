/* SPDX-License-Identifier: Apache-2.0
 * Architecture-independent fixture. The producer's frames are checked
 * before writing. A consumer decodes bytes from the other architecture. */
#include "parallel.h"
#include "integrity.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#define REQUIRE(x) do { if(!(x)){ fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
static uint32_t rng;
static unsigned next_byte(void) {
    rng ^= rng<<13; rng ^= rng>>17; rng ^= rng<<5;
    return rng>>24;
}

static void generate(uint8_t *x,size_t n,unsigned family) {
    rng=171+family;
    for(size_t i=0;i<n;i++) {
        unsigned r=next_byte();
        switch(family) {
        case 0: x[i]=(uint8_t)(32+(r&31)); break;
        case 1: x[i]=(uint8_t)r; break;
        case 6: x[i]=(uint8_t)(i+(r&7)); break;
        case 2: x[i]=i%8192<4096?(r&7):x[i-4096]; break;
        default: x[i]=(uint8_t)(r&3);
        }
    }
}

int main(int argc,char **argv) {
    REQUIRE(argc==3 && (!strcmp(argv[1],"write") || !strcmp(argv[1],"read")));
    const int write_mode=!strcmp(argv[1],"write");
    FILE *fp=fopen(argv[2],write_mode?"wbx":"rb");
    REQUIRE(fp);
    REQUIRE(~p4_crc(UINT32_MAX,(const uint8_t*)"123456789",9)==UINT32_C(0xe3069283));
    const int threads[]={1,2,4,8,10,16};
    kolmo_crew *team=kolmo_crew_create(16);
    REQUIRE(team && kolmo_crew_size(team)==16);
    unsigned trials=0;
    for(unsigned case_id=0;case_id<7;case_id++) {
        size_t sizes[]={1048593,65537,1572865,4096,3*1048576+1,0,65535};
        unsigned shifts[]={16,14,16,14,18,0,0};
        size_t n=sizes[case_id],cap=n+24,a=p3_auto_enc_bytes(n),b=p3_sampled_dec_bytes(n);
        uint8_t *raw=malloc(n+1),*frame=malloc(cap+1),*alt=malloc(cap+1),*restored=malloc(n+1);
        void *w=malloc((a>b?a:b)+1);
        REQUIRE(raw && frame && alt && restored && w);
        generate(raw,n,case_id==6?6:case_id%4);
        size_t len=0;
        REQUIRE(!p3_pack_sampled(raw,n,frame,cap,&len,w,a,7,shifts[case_id]));
        if(case_id==0 || case_id==4) REQUIRE((frame[2]&128) && frame[3]==shifts[case_id]);
        if(case_id==6) REQUIRE((frame[2]>>3)==8);
        if(write_mode) REQUIRE(fwrite(frame,1,len,fp)==len);
        else {
            REQUIRE(fread(alt,1,len,fp)==len && !memcmp(frame,alt,len));
            memcpy(frame,alt,len);
        }
        REQUIRE(p4_soft(0,frame,len)==p4_crc(0,frame,len));
        for(size_t t=0;t<sizeof(threads)/sizeof(*threads);++t) {
            int k=threads[t];
            size_t z=0;
            memset(w,0xa5,a);
            alt[len]=19; restored[n]=33;
            REQUIRE(!p4_pack_crew(raw,n,alt,len,&z,w,a,7,shifts[case_id],team,k));
            REQUIRE(z==len && !memcmp(frame,alt,len) && alt[len]==19);
            memset(w,0x5a,b);
            REQUIRE(!p3_unpack_crew(frame,len,restored,n,w,b,team,k));
            REQUIRE(!memcmp(raw,restored,n) && restored[n]==33);
            trials++;
        }
        if(n) {
            size_t unused;
            REQUIRE(p3_unpack_crew(frame,len,restored,n,w,b-1,team,10) || !(frame[2]&128));
            REQUIRE(p4_pack_crew(raw,n,alt,len-1,&unused,w,a,7,shifts[case_id],team,10) && !unused);
        }
        if(case_id==3 || case_id==5) {
            for(size_t j=0;j<24*8;j++) {
                frame[j/8]^=(uint8_t)(1u<<(j%8));
                REQUIRE(p3_unpack_crew(frame,len,restored,n,w,b,team,4));
                frame[j/8]^=(uint8_t)(1u<<(j%8));
            }
        }
        free(raw); free(frame); free(alt); free(restored); free(w);
    }
    if(!write_mode) REQUIRE(fgetc(fp)==EOF && !ferror(fp));
    REQUIRE(!fclose(fp));
    kolmo_crew_destroy(team);
    printf("%s: %u crew round trips, 384 header bit checks\n",argv[1],trials);
    return 0;
}
