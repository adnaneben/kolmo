/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code (lane B). Research probe, not part of the codec.
 * sample_probe: per block, the estimates a trial could use, to compare offline with mode_oracle's exact sizes.
 *   sample_probe FILE BLOCK K L
 *     BLOCK 1 or 4 (MiB); K chunks of L bytes per 4 MiB (scaled down for shorter blocks), spread evenly.
 * One TSV line per block: file block index n e_static e_delta e_mean (order-0 estimates of the whole block, bytes)
 *   s_bytes s_col s_diff1..s_diff32 s_copy_raw s_copy_red red_m i_sample
 * s_col: BWT+run coder bytes of the concatenated sample; s_diffL: the same after a lag-L lane delta of each chunk;
 * s_copy_raw / s_copy_red: column bytes of the sample chunks taken from the block / from reduce()'s output for
 * the same input ranges (0 when reduce() does not pass the 7/8 test); red_m: reduce() output bytes.
 */
#include "frame.c"
#include <stdio.h>
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>

static uint64_t instr(void) {
    struct rusage_info_v4 ri;
    if(proc_pid_rusage(getpid(),RUSAGE_INFO_V4,(rusage_info_t *)&ri)) return 0;
    return ri.ri_instructions;
}
static unsigned bwt_size(const uint8_t *x,unsigned m,uint8_t *u,int32_t *order,uint8_t *dst) {
    int32_t primary=0;
    if(!m) return 0;
    if(b4_forward(x,u,order,(int)m,LARGE,&primary,1)) return 0;
    return (unsigned)runs_fast(u,NULL,m,dst,NULL,m);
}
/* integer log2 in Q16, exact and deterministic (repeated squaring); frame.c later got the same as lg16() */
static uint32_t plg16(uint64_t x) {
    if(!x) return 0;
    unsigned e=63-(unsigned)__builtin_clzll(x);
    uint64_t m=e<=31?x<<(31-e):x>>(e-31);
    uint32_t frac=0;
    for(int i=15;i>=0;i--) {
        m=(m*m)>>31;
        if(m>=(UINT64_C(1)<<32)) { m>>=1; frac|=1u<<i; }
    }
    return (e<<16)|frac;
}
static unsigned h0(const unsigned h[256],unsigned n) {
    uint64_t bits=(uint64_t)n*plg16(n);
    for(int c=0;c<256;c++) if(h[c]) bits-=(uint64_t)h[c]*plg16(h[c]);
    return (unsigned)(bits>>19);
}
/* reduce() with a map from input position to output position (out_at[i] = output offset of input i's token) */
static unsigned reduce_map(const uint8_t *x,unsigned n,uint8_t *z,uint32_t *dict,unsigned *out_at) {
    unsigned used=0;
    for(unsigned i=0;i<n;) {
        if(n-used<6) return 0;
        out_at[i]=used;
        if(i>=6) {
            unsigned h=slot_of(hash6(x+i-6)),back=dict[h];
            dict[h]=i;
            if(back && n-i>=MIN_COPY && x[back]==x[i]) {
                unsigned len=1;
                while(len<n-i && x[back+len]==x[i+len]) len++;
                if(len>=MIN_COPY) {
                    z[used++]=ESCAPE;
                    unsigned v=len-MIN_COPY+1;
                    while(v>=128) { z[used++]=(uint8_t)(128|(v&127)); v>>=7; }
                    z[used++]=(uint8_t)v;
                    for(unsigned k=1;k<len;k++) out_at[i+k]=out_at[i];
                    i+=len;
                    continue;
                }
            }
        }
        z[used++]=x[i];
        if(x[i]==ESCAPE) z[used++]=0;
        i++;
    }
    out_at[n]=used;
    return used;
}
int main(int argc,char **argv) {
    if(argc<5) { fprintf(stderr,"usage: sample_probe FILE 1|4 K L\n"); return 2; }
    FILE *f=fopen(argv[1],"rb");
    if(!f) { perror(argv[1]); return 1; }
    fseek(f,0,SEEK_END); long len=ftell(f); fseek(f,0,SEEK_SET);
    uint8_t *x=malloc(len?len:1);
    if(fread(x,1,len,f)!=(size_t)len) return 1;
    fclose(f);
    const char *base=strrchr(argv[1],'/'); base=base?base+1:argv[1];
    unsigned block=atoi(argv[2])==1?SMALL:LARGE,K=(unsigned)atoi(argv[3]),L=(unsigned)atoi(argv[4]);
    uint8_t *u=malloc(LARGE),*v=malloc(LARGE),*dst=malloc(LARGE),*red=malloc(LARGE),*smp=malloc(LARGE);
    unsigned *out_at=malloc(4*((size_t)LARGE+1));
    int32_t *order=malloc(4*(size_t)LARGE+4);
    uint32_t *dict=malloc(DICT*sizeof *dict);
    for(unsigned at=0,i=0;at<(unsigned)len;at+=block,i++) {
        unsigned n=(unsigned)len-at<block?(unsigned)len-at:block;
        const uint8_t *b=x+at;
        unsigned hs[256]={0},hd[256]={0},hm[256]={0};
        for(unsigned k=0;k<n;k++) {
            hs[b[k]]++;
            hd[(uint8_t)(b[k]-(k?b[k-1]:0))]++;
            hm[(uint8_t)(b[k]-(k<3?0:avg(b+k)))]++;
        }
        /* chunk length scaled to the block: L per 4 MiB */
        unsigned l=(unsigned)((uint64_t)L*n/LARGE); if(l<256) l=n<256*K?n/K:256;
        unsigned k_=K; if((uint64_t)l*K>n) { k_=1; l=n; }
        uint64_t t0=instr();
        unsigned s=0;
        unsigned starts[64];
        for(unsigned c=0;c<k_;c++) {
            unsigned st=(unsigned)(((uint64_t)(2*c+1)*n/(2*k_)))-l/2;
            if(st+l>n) st=n-l;
            starts[c]=st;
            memcpy(smp+s,b+st,l); s+=l;
        }
        unsigned scol=bwt_size(smp,s,u,order,dst);
        uint64_t t1=instr();
        unsigned sd[6];
        for(int j=0;j<6;j++) {
            unsigned lag=1u<<j,q=0;
            for(unsigned c=0;c<k_;c++) {
                const uint8_t *p=smp+c*l;
                for(unsigned lane=0;lane<lag;lane++)
                    for(unsigned r=lane;r<l;r+=lag) v[q++]=(uint8_t)(p[r]-(r>=lag?p[r-lag]:0));
            }
            sd[j]=bwt_size(v,s,u,order,dst);
        }
        memset(dict,0,DICT*sizeof *dict);
        unsigned m=n>=1024?reduce_map(b,n,red,dict,out_at):0;
        unsigned sred=0,sraw=0,sloc=0;
        if(m && m+4<=n*7/8) {
            unsigned q=0;
            for(unsigned c=0;c<k_;c++) {
                unsigned a=out_at[starts[c]],e=out_at[starts[c]+l];
                memcpy(v+q,red+a,e-a); q+=e-a;
            }
            sred=bwt_size(v,q,u,order,dst);
            sraw=scol;
            /* local-fair arm: each chunk reduced on its own (fresh dictionary), so that both arms see the same data */
            q=0;
            for(unsigned c=0;c<k_;c++) {
                memset(dict,0,DICT*sizeof *dict);
                unsigned z=reduce(smp+c*l,l,v+q,dict,l);
                if(!z) { memcpy(v+q,smp+c*l,l); z=l; }
                q+=z;
            }
            sloc=bwt_size(v,q,u,order,dst);
        }
        printf("%s\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u",base,block>>20,i,n,h0(hs,n),h0(hd,n),h0(hm,n),s,scol);
        for(int j=0;j<6;j++) printf("\t%u",sd[j]);
        printf("\t%u\t%u\t%u\t%llu\t%u\n",sraw,sred,m,(unsigned long long)(t1-t0),sloc);
        fflush(stdout);
    }
    return 0;
}
