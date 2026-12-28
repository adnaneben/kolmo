/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Test and timing of lane E1's prefilter ring (copy.h, E1c):
 * for each file (first min(size, 64 MiB) bytes, one block) and each helper count H in 0..HMAX, reduce_step_ring()
 * with a ring filled by H helper threads (pthreads running pre_ring_help(), as frame.c's encode()) must give exactly
 * reduce_step()'s result: return value, state, output bytes and the whole dictionary. The prefix test and the cap are
 * frame.c's (prefilter_args(): check = n/8, cap = n*7/8 - 4), and a second pass uses pause = n/8 then resumes without
 * the ring (as encode_column_j() does after P5). Times are min of REPS (development hints only). Under
 * ThreadSanitizer (probes-e1/build.sh ringtest_tsan) this is the ring's race test.
 *   ringtest REPS HMAX FILE...      exit 1 at the first difference
 */
#include "copy.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec*1e-9; }
static void *helper(void *g) { pre_ring_help((PreRing *)g); return NULL; }
typedef struct { int ret; ReduceAt at; } Res;
static Res run(const uint8_t *x,unsigned n,uint8_t *z,uint32_t *dict,uint32_t *e,int H,unsigned pause,double *t) {
    unsigned check=n>=(1u<<18)?n/8:UINT32_MAX,cap=n*7/8-4;
    Res r={0};
    r.at=(ReduceAt){.check=check};
    memset(dict,0,DICT*sizeof *dict);
    double t0=now();
    if(H<0) r.ret=reduce_step(&r.at,x,n,z,dict,cap,pause);
    else {
        PreRing g;
        pre_ring_init(&g,x,n,e);
        pthread_t th[8];
        int nh=0;
        for(int h=0;h<H;h++) if(!pthread_create(&th[nh],NULL,helper,&g)) nh++;
        r.ret=reduce_step_ring(&r.at,x,n,z,dict,cap,pause,&g);
        atomic_store_explicit(&g.stop,1,memory_order_release);
        for(int h=0;h<nh;h++) pthread_join(th[h],NULL);
    }
    if(r.ret==0) r.ret=reduce_step(&r.at,x,n,z,dict,cap,UINT32_MAX)+10; /* resumed after a pause, without the ring */
    *t=now()-t0;
    return r;
}
int main(int argc,char **argv) {
    if(argc<4) return 2;
    int reps=atoi(argv[1]),hmax=atoi(argv[2]);
    size_t capb=(size_t)64<<20;
    if(getenv("SB_CAP")) capb=(size_t)atol(getenv("SB_CAP"));
    uint8_t *x=malloc(capb+64),*z0=malloc(capb+64),*z1=malloc(capb+64);
    uint32_t *d0=malloc(DICT*4),*d1=malloc(DICT*4),*e=malloc((size_t)PRE_CHUNKS*PRE_CHUNK*4);
    long checks=0;
    for(int f=3;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        unsigned n=(unsigned)fread(x,1,capb,fp); fclose(fp);
        const char *b=strrchr(argv[f],'/'); b=b?b+1:argv[f];
        for(int pz=0;pz<2;pz++) {
            unsigned pause=pz?(n>=(1u<<18)?n/8:UINT32_MAX):UINT32_MAX;
            if(pz && pause==UINT32_MAX) continue;
            double tb=1e9,t;
            Res ref={0};
            for(int r=0;r<reps;r++) { ref=run(x,n,z0,d0,NULL,-1,pause,&t); if(t<tb) tb=t; }
            printf("%-34s n=%9u pause=%d ret %2d used %9u  base %7.2f ms",b,n,pz,ref.ret,ref.at.used,tb*1e3);
            for(int H=0;H<=hmax;H++) {
                double th=1e9;
                for(int r=0;r<reps;r++) {
                    memset(z1,0x5a,n);
                    Res got=run(x,n,z1,d1,e,H,pause,&t);
                    if(t<th) th=t;
                    unsigned u=ref.at.used;
                    int same=got.ret==ref.ret && got.at.i==ref.at.i && got.at.used==u && got.at.check==ref.at.check &&
                             !memcmp(d0,d1,DICT*4) && (ref.ret<0 || !memcmp(z0,z1,u));
                    checks++;
                    if(!same) { printf("\nRINGTEST DIFFERENT %s H=%d pause=%d\n",b,H,pz); return 1; }
                }
                printf("  H%d %7.2f (%+.0f%%)",H,th*1e3,100*(th/tb-1));
            }
            printf("\n");
            fflush(stdout);
        }
    }
    printf("RINGTEST PASS %ld checks\n",checks);
    return 0;
}
