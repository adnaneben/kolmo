/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-25 (lane R6FIX): new file, a probe, not codec code. Dumps, for one 32-64 MiB input, the raw material of
 * candidate signals of lite's split guard, version 3, into a binary file for analysis in Python (probes-r6fix/ana4.py):
 *   header: n, h (= n/2), K, W
 *   pos[K] (u32), wt[K] (u32: lane G2's literal weight 2^(H0-5) x 1024 of the 256 bytes at the window)
 *   own[K*W], fst[K*W] (u8: lane G2's longest OWN / FIRST repeat over each probe position, 12-gram scan)
 *   o8[K*W], f8[K*W] (u8: hits of the 8-gram scan below, OWN / FIRST, counts capped at 255)
 *   trial costs of the whole and both halves: method lag eraw edbest same o0 col diff run (u32 each, x3)
 * The 8-gram scan: the same probe positions, keyed by their 8 bytes (table of 2^18 slots, chained by a next index so
 * that every probe position with a given key is reached), the input read at every 8th position j: each probe position
 * q > j with the same 8 bytes counts one hit, OWN when j is in q's half, FIRST when q is in the second half and j in the
 * first; at most 16 chain entries per read position (keys shared by many probe positions: zeros). No extension: what the 12-gram scan cannot see (repeats of 8-16 bytes: records, short pieces).
 *   feat4 FILE OUT */
#include "../frame.c"
#include <stdio.h>
typedef struct { unsigned method,lag,eraw,ed,same,o0,col,diff,run; } TC;
/* trial_body()'s decision with its costs exposed (same code path, probe only) */
static TC trial_costs(const uint8_t *x,unsigned n) {
    TC t; memset(&t,0,sizeof t);
    unsigned s=trial_sample_capped(n),k=TRIAL_CHUNKS,len=s/k;
    uint8_t *buf=malloc(4*(size_t)s); int32_t *order=malloc(4*(size_t)s+4);
    uint8_t *smp=buf,*v=buf+s,*col=buf+2*(size_t)s,*dst=buf+3*(size_t)s;
    for(unsigned c=0;c<k;c++) {
        unsigned at=(unsigned)((uint64_t)(2*c+1)*n/(2*k))-len/2;
        if(at+len>n) at=n-len;
        memcpy(smp+(size_t)c*len,x+at,len);
    }
    Stats st; stats(smp,k,len,&st);
    t.eraw=st.eraw; t.ed=st.ed[st.best_lag]; t.same=st.same; t.o0=st.o0;
    int try_diff=(uint64_t)st.ed[st.best_lag]*32<=(uint64_t)st.eraw*31;
    int try_run=(uint64_t)st.same*2>=s;
    int maybe_flat=(uint64_t)st.o0*32>=(uint64_t)s*31;
    unsigned best=COLUMN,cost=0,lag=0;
    if(try_diff || try_run || maybe_flat) {
        cost=column_cost(smp,s,order,col,dst); t.col=cost;
        if(try_diff) {
            unsigned L=1u<<st.best_lag,q=0;
            for(unsigned c=0;c<k;c++) {
                const uint8_t *p=smp+(size_t)c*len;
                for(unsigned lane=0;lane<L;lane++) for(unsigned i=lane;i<len;i+=L) v[q++]=(uint8_t)(p[i]-(i>=L?p[i-L]:0));
            }
            unsigned d=column_cost(v,s,order,col,dst); t.diff=d;
            if(beats(d,cost,19,20)) { best=DIFFERENCE; cost=d; lag=L; }
        }
        if(try_run) {
            unsigned r=(unsigned)runs_fast(smp,NULL,s,dst,NULL,s); if(!r) r=s; t.run=r;
            if(beats(r,cost,19,20)) { best=DIRECT_RUN; cost=r; lag=0; }
        }
        if((try_diff || maybe_flat) && beats(st.o0,cost,17,20)) { best=st.o0mode; lag=0; }
    }
    t.method=best; t.lag=lag;
    free(buf); free(order);
    return t;
}
enum { B8=18 };
int main(int argc,char **argv) {
    char outp[4096];
    if(argc<3) { /* featrun.py: OUT = $DUMP/$SET_$NAME.bin */
        const char *d=getenv("DUMP"),*nm=getenv("NAME"),*se=getenv("SET");
        if(argc<2 || !d || !nm) return 2;
        snprintf(outp,sizeof outp,"%s/%s_%s.bin",d,se?se:"x",nm);
        for(char *c=outp+strlen(d)+1;*c;c++) if(*c==':' || *c=='/') *c='_';
    } else snprintf(outp,sizeof outp,"%s",argv[2]);
    FILE *fp=fopen(argv[1],"rb"); if(!fp) { perror(argv[1]); return 2; }
    fseek(fp,0,SEEK_END); size_t n=(size_t)ftell(fp); fseek(fp,0,SEEK_SET);
    uint8_t *x=malloc(n?n:1); if(!x || fread(x,1,n,fp)!=n) return 2;
    fclose(fp);
    if(n<=J_BIG || n>J_ONE) { printf("%s\toutside\n",getenv("NAME")?getenv("NAME"):argv[1]); return 0; }
    G2Mem *m=calloc(1,sizeof *m);
    G2Stat st; (void)g2_keep(m,x,n,&st);
    size_t h=n/2;
    uint32_t wt[G2_K];
    { uint16_t hist[256]; memset(hist,0,sizeof hist);
      for(unsigned k=0;k<G2_K;k++) {
        const uint8_t *p=x+m->pos[k]; uint32_t s=0;
        for(unsigned i=0;i<256;i++) hist[p[i]]++;
        for(unsigned i=0;i<256;i++) { uint32_t c=hist[p[i]]; if(c) { s+=c*g2_lg(c); hist[p[i]]=0; } }
        int e=(int)(8192-s/256)-5*1024; int ip=e>=0?e>>10:-((-e+1023)>>10);
        wt[k]=(uint32_t)(((uint64_t)(1024+(e-ip*1024))<<(ip+5))>>5); } }
    /* 8-gram scan */
    uint32_t *head=calloc(1u<<B8,4),*next=calloc(G2_P,4);
    uint8_t *o8=calloc(G2_P,1),*f8=calloc(G2_P,1);
    for(unsigned i=0;i<G2_P;i++) {
        size_t q=m->pos[i/G2_W]+i%G2_W; uint64_t v=ld64(x+q)*UINT64_C(0x9E3779B97F4A7C15);
        uint32_t s=(uint32_t)(v>>(64-B8)); next[i]=head[s]; head[s]=i+1;
    }
    for(size_t j=0;j+8<=n;j+=8) {
        uint64_t key=ld64(x+j),v=key*UINT64_C(0x9E3779B97F4A7C15);
        unsigned walk=0;
        for(uint32_t e=head[(uint32_t)(v>>(64-B8))];e && walk<16;e=next[e-1],walk++) {
            unsigned i=e-1; size_t q=m->pos[i/G2_W]+i%G2_W;
            if(j>=q || ld64(x+q)!=key) continue;
            if((j<h)==(q<h)) { if(o8[i]<255) o8[i]++; }
            else if(f8[i]<255) f8[i]++;
        }
    }
    /* variant: single-entry 8-gram table (the last probe position per slot), read at every 32nd position (the 12-gram
     * scan's positions): bit 0 OWN hit, bit 1 FIRST hit, per probe position */
    uint32_t *t1=calloc(1u<<17,4); uint8_t *s8=calloc(G2_P,1);
    for(unsigned i=0;i<G2_P;i++) {
        size_t q=m->pos[i/G2_W]+i%G2_W; uint64_t v=ld64(x+q)*UINT64_C(0x9E3779B97F4A7C15);
        t1[(uint32_t)(v>>(64-17))]=i+1;
    }
    for(size_t j=0;j+12<=n;j+=32) {
        uint64_t key=ld64(x+j),v=key*UINT64_C(0x9E3779B97F4A7C15);
        uint32_t e=t1[(uint32_t)(v>>(64-17))];
        if(!e) continue;
        unsigned i=e-1; size_t q=m->pos[i/G2_W]+i%G2_W;
        if(j>=q || ld64(x+q)!=key) continue;
        s8[i]|=(j<h)==(q<h)?1:((q>=h)?2:0);
    }
    TC tw=trial_costs(x,(unsigned)n),ta=trial_costs(x,(unsigned)((n+1)/2)),tb=trial_costs(x+(n+1)/2,(unsigned)(n-(n+1)/2));
    FILE *fo=fopen(outp,"wb"); if(!fo) return 3;
    uint32_t hd[4]={(uint32_t)n,(uint32_t)h,G2_K,G2_W};
    fwrite(hd,4,4,fo); fwrite(m->pos,4,G2_K,fo); fwrite(wt,4,G2_K,fo);
    fwrite(m->own,1,G2_P,fo); fwrite(m->fst,1,G2_P,fo); fwrite(o8,1,G2_P,fo); fwrite(f8,1,G2_P,fo); fwrite(s8,1,G2_P,fo);
    fwrite(&tw,sizeof tw,1,fo); fwrite(&ta,sizeof ta,1,fo); fwrite(&tb,sizeof tb,1,fo);
    fclose(fo);
    printf("%s\tok %u/%u %u/%u %u/%u\n",getenv("NAME")?getenv("NAME"):argv[1],tw.method,tw.lag,ta.method,ta.lag,tb.method,tb.lag);
    return 0;
}
