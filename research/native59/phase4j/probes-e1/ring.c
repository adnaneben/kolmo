/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Go/no-go probe of ROUND6.md lane E1 step 2 (the prefilter's
 * hashes computed ahead on idle threads, consumed by reduce_step()). One thread, no ring: the slot (slot_of(hash6()))
 * and the tag (tag64()) of EVERY position are computed beforehand into two arrays (the work the helper threads would
 * do), then a copy of reduce_step()'s fast literal loop that loads them instead of computing them runs, and its time
 * is compared with reduce_step() itself on the same block (min of REPS, alternated). The output and the final state
 * must be identical (checked). If the consumer is not clearly faster than reduce_step(), step 2 cannot pay: the
 * prefilter thread's wall is the consumer's time. The hash is the 6-byte context hash of an LZP-like prefilter
 * (C. Bloom, "LZP: a new data compression algorithm", DCC 1996) with Knuth's multiplicative hashing (TAOCP vol. 3,
 * section 6.4); both are copy.h's, unchanged.
 *   cc -O3 -mcpu=native -I.. ring.c -o ring && ./ring REPS FILE...   (first 32 MiB of each file, one block)
 */
#include "copy.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_UPTIME_RAW,&t); return t.tv_sec+t.tv_nsec*1e-9; }
/* reduce_step() with the fast loop's slot and tag read from hs[i], ts[i]; everything else as copy.h */
static int reduce_step_pre(ReduceAt *r,const uint8_t *x,unsigned n,uint8_t *z,uint32_t *dict,unsigned cap,
                           unsigned pause,const uint32_t *hs,const uint32_t *ts) {
    unsigned i=r->i,used=r->used,check=r->check;
    uint32_t a=r->a;
    int valid=r->valid;
    int tags=n<=(1u<<TAG_SHIFT);
    uint32_t pmask=tags?(1u<<TAG_SHIFT)-1:UINT32_MAX;
    unsigned fast_end=n>=MIN_COPY?n-MIN_COPY+1:0,lim=n>6?(cap<n-6?cap:n-6):0;
    for(;i<n;) {
        if(n-used<6) return -1;
        if(used>cap) return -1;
        if(i>=check) { if((uint64_t)used*32>(uint64_t)i*31) return -1; check=UINT32_MAX; }
        if(i>=pause) { r->i=i; r->used=used; r->check=check; r->a=a; r->valid=valid; return 0; }
        if(i>=6) {
            if(!valid) { a=hash6(x+i-6); valid=1; }
            unsigned stop=fast_end<check?fast_end:check;
            if(stop>pause) stop=pause;
            if(tags && i<stop && used<=lim) {
                unsigned delta=used-i,end=stop-i<=lim-used?stop:i+(lim-used)+1;
                int copied=0;
                for(;;) {
                    unsigned h=hs[i];
                    uint32_t e=dict[h],t=ts[i];
                    dict[h]=i|t;
                    unsigned back=e&pmask;
                    if(back && (e&~pmask)==t && ld64(x+back+MIN_COPY-8)==ld64(x+i+MIN_COPY-8) && x[back]==x[i]) {
                        unsigned len=match_len(x+back,x+i,n-i);
                        if(len>=MIN_COPY) {
                            used=i+delta;
                            z[used++]=ESCAPE;
                            unsigned v=len-MIN_COPY+1;
                            while(v>=128) { z[used++]=(uint8_t)(128|(v&127)); v>>=7; }
                            z[used++]=(uint8_t)v;
                            i+=len; valid=0; copied=1;
                            break;
                        }
                    }
                    uint8_t c=x[i];
                    z[i+delta]=c;
                    i++;
                    if(c==ESCAPE) {
                        z[i+delta]=0; delta++;
                        unsigned u=i+delta;
                        end=u>lim?i:stop-i<=lim-u?stop:i+(lim-u)+1;
                    }
                    if(i>=end) break;
                }
                if(!copied) { used=i+delta; a=hash6(x+i-6); } /* the rolling value, recomputed once at the exit */
                continue;
            }
            unsigned h=slot_of(a);
            uint32_t e=dict[h],t=tags && n-i>=MIN_COPY?tag64(x+i):0;
            dict[h]=i|t;
            unsigned back=e&pmask;
            if(back && n-i>=MIN_COPY && (e&~pmask)==t && ld64(x+back+MIN_COPY-8)==ld64(x+i+MIN_COPY-8) && x[back]==x[i]) {
                unsigned len=match_len(x+back,x+i,n-i);
                if(len>=MIN_COPY) {
                    z[used++]=ESCAPE;
                    unsigned v=len-MIN_COPY+1;
                    while(v>=128) { z[used++]=(uint8_t)(128|(v&127)); v>>=7; }
                    z[used++]=(uint8_t)v;
                    i+=len; valid=0;
                    continue;
                }
            }
        }
        z[used++]=x[i];
        if(x[i]==ESCAPE) z[used++]=0;
        if(valid) a=roll6(a,x[i-6],x[i]);
        i++;
    }
    r->i=i; r->used=used; r->check=check; r->a=a; r->valid=valid;
    return 1;
}
int main(int argc,char **argv) {
    int reps=atoi(argv[1]);
    size_t capb=(size_t)32<<20;
    uint8_t *x=malloc(capb+64),*z1=malloc(capb+64),*z2=malloc(capb+64);
    uint32_t *d1=malloc(DICT*4),*d2=malloc(DICT*4),*hs=malloc(capb*4),*ts=malloc(capb*4);
    for(int f=2;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        unsigned n=(unsigned)fread(x,1,capb,fp); fclose(fp);
        unsigned check=n>=(1u<<18)?n/8:UINT32_MAX,cap=n*7/8-4;
        double tb=1e9,tp=1e9,th=1e9;
        int rb=0,rp=0; ReduceAt ab={0},ap={0};
        for(int r=0;r<reps;r++) {
            double t0=now();
            memset(d1,0,DICT*4); ab=(ReduceAt){.check=check};
            rb=reduce_step(&ab,x,n,z1,d1,cap,UINT32_MAX);
            double t1=now();
            for(unsigned i=6;i<n;i++) hs[i]=slot_of(hash6(x+i-6));
            for(unsigned i=0;i+MIN_COPY<=n;i++) ts[i]=tag64(x+i);
            double t2=now();
            memset(d2,0,DICT*4); ap=(ReduceAt){.check=check};
            rp=reduce_step_pre(&ap,x,n,z2,d2,cap,UINT32_MAX,hs,ts);
            double t3=now();
            if(t1-t0<tb) tb=t1-t0;
            if(t2-t1<th) th=t2-t1;
            if(t3-t2<tp) tp=t3-t2;
        }
        int same=rb==rp && ab.i==ap.i && ab.used==ap.used && !memcmp(z1,z2,ab.used) && !memcmp(d1,d2,DICT*4);
        const char *b=strrchr(argv[f],'/'); b=b?b+1:argv[f];
        printf("%-34s n=%9u ret %2d at i=%9u  reduce_step %7.2f ms  precomputed loop %7.2f ms (%+.1f%%)  hashing %7.2f ms  %s\n",
               b,n,rb,ab.i,tb*1e3,tp*1e3,100*(tp/tb-1),th*1e3,same?"SAME":"DIFFERENT");
    }
    return 0;
}
