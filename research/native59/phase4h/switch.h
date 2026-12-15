/* SPDX-License-Identifier: Apache-2.0
 * Include inside a temporary one-shot Kolmo translation unit only.
 * In K4N1 builds the replacement is available at block level only. */
#include <stdio.h>
#include <stdlib.h>
typedef unsigned char hbyte;
#define HDECLARE(k) size_t h4##k##_enc(const hbyte*,size_t,hbyte*,size_t); \
                    int h4##k##_dec(const hbyte*,size_t,hbyte*,size_t)
HDECLARE(b); HDECLARE(e); HDECLARE(j);

/* Detect a repeated substring on a sparse first-half grid against all
 * second-half starts in one bounded window. Confirm by byte comparison. */
static int h4_pick(const hbyte *x,size_t n) {
    if(n<1024 || n>(2u<<20)) return 0;
    enum { samples=512 };
    static const int stride[]={1,2,3,4,5,6,8,10,12,16,20,24,32};
    int score[13]={0}, head[13]={0};
    unsigned ascii=0,zero=0;
    for(size_t j=0;j<samples;j++){
        size_t i=64+j*(n-64)/samples;
        /* Dither within the same local record to avoid stride-alias sampling. */
        if(i+31<n) i+=(j*13)%32;
        ascii+= (x[i]>=32 && x[i]<=126) || x[i]==10 || x[i]==9;
        zero+=x[i]==0;
        for(int k=0;k<13;k++){
            int s=stride[k];
            score[k]+=x[i]==x[i-s];
            head[k]+=(hbyte)(x[i]-2*x[i-s]+x[i-2*s])==0;
        }
    }
    int gain=0;
    for(int k=1;k<13;k++){
        int v=(score[k]>head[k]?score[k]:head[k])-score[0];
        if(v>gain) gain=v;
    }
    int arm=0;
    /* Concentrated periodic structure, avoiding plain prose and near-constant runs. */
    if(ascii<444 && zero<497 && gain>=112) arm='j';
#ifdef H4_COLUMNS
    /* Dispersion across records matters. Test four separated slabs, including
     * consecutive rows within each slab so a period cannot alias to one phase. */
    int best=0;
    if(ascii<444 && zero<497) {
        for(int k=1;k<13;k++){
            size_t s=(size_t)stride[k];
            unsigned same[32]={0};
            size_t rows=n/s;
            for(unsigned q=0;q<4;q++){
                size_t base=(rows-8)*q/3;
                for(unsigned h=0;h<8;h++)
                    for(unsigned c=0;c<s;c++) same[c]+=x[(base+h)*s+c]==x[c];
            }
            unsigned frozen=0;
            for(unsigned c=0;c<s;c++) frozen+=same[c]==32;
            int pct=(int)(100*frozen/s);
            if(pct>best) best=pct;
        }
    }
    arm=best>=50 && best<100 ? 'j' : 0;
    gain=best;
#endif
    unsigned probes=0,hits=0;
    if(!arm && ascii<335 && zero<64 && n>=8192){
        unsigned table[4096]={0};
#ifdef H4_COLUMNS
        size_t witness=0;
#endif
        for(unsigned j=0;j<1024;j++){
            size_t i=(n/2-32)*j/1024;
            table[(get32(x+i)*UINT32_C(2654435761))>>20]=(unsigned)i+1;
        }
        size_t start=n/2;
        for(size_t i=start;i+32<=n && i<start+16384;i++){
            unsigned q=table[(get32(x+i)*UINT32_C(2654435761))>>20];
            probes++;
            if(q && !memcmp(x+i,x+q-1,32)){
#ifdef H4_COLUMNS
                size_t gap=i-(q-1);
                if(gap!=witness){witness=gap;hits=0;}
#endif
                hits++; i+=31;
                if(hits>=3){arm='e';break;}
            }
        }
    }
#ifdef H4_LOG
    fprintf(stderr,"pick %d %u %u %d %u %u\n",arm,ascii,zero,gain,probes,hits);
#else
    (void)probes;
#endif
    return arm;
}
#ifndef H4_OLD
/* No sorter for nested bzip2 in this lab. Fail closed even if called. */
int32_t kolmo_sais_bwt_aux(const uint8_t *t,uint8_t *u,int32_t *a,int32_t n,int32_t r,int32_t *i,int32_t nt) {
    (void)t;(void)u;(void)a;(void)n;(void)r;(void)i;(void)nt;
    abort();
}
static size_t h4_priv(int arm,const hbyte *x,size_t n,hbyte *o,size_t cap) {
    if(n<3 || n>(2u<<20) || cap<2) return 0;
    size_t z=0;
    if(arm=='b') z=h4b_enc(x,n,o+1,cap-1);
    if(arm=='j') z=h4j_enc(x,n,o+1,cap-1);
    if(arm=='e') z=h4e_enc(x,n,o+1,cap-1);
    if(!z || z+1>=n || z>=cap) return 0;
    o[0]=(hbyte)arm;
    return z+1;
}
static size_t h4_top(codec_ctx *x,int c,int l,const hbyte *p,size_t n,hbyte *o,size_t cap) {
    if(c!=C_BWT) return codec_compress(x,c,l,p,n,o,cap);
    size_t z=h4_priv('b',p,n,o,cap);
#ifdef H4_LOG
    fprintf(stderr,"attempt %d %zu %zu %zu\n",'b',n,cap,z);
#endif
    return z;
}
static int h4_read(codec_ctx *x,int c,const hbyte *p,size_t z,hbyte *o,size_t n) {
    if(c!=C_BWT) return codec_decompress(x,c,p,z,o,n);
    if(z<2 || z>=n || n>(2u<<20)) return -1;
    if(*p=='b') return h4b_dec(p+1,z-1,o,n);
    if(*p=='j') return h4j_dec(p+1,z-1,o,n);
    if(*p=='e') return h4e_dec(p+1,z-1,o,n);
    return -1;
}
#endif

/* New root rule, unchanged system on a miss. Use the original full width
 * header/index/plan, charge the tag, and keep the stock block checksum. */
int64_t h4_system(const hbyte *p,size_t n,hbyte *out,size_t cap,const kolmo_params *params,int level,int route){
    if(n>(2u<<20) || params->mem_limit!=((uint64_t)1<<30)) return -1;
    int arm=route && level==9 ? h4_pick(p,n) : 0;
    if(!arm) return kolmo_compress(p,n,out,cap,params);
    if(cap<n+52) return -1;
    memset(out,0,52);
#ifdef H4_OLD
    memcpy(out,"CZN1",4);
    const kolmo_bwt_params def=KOLMO_BWT_DEFAULTS;
    int rc=kolmo_bwt_compress(p,out+52,cap-52,(int)n,&def,params->threads);
    size_t z=rc>0 && (size_t)rc<n ? (size_t)rc:0;
#else
    memcpy(out,"K4N1",4);
    size_t z=h4_priv(arm,p,n,out+52,cap-52);
#endif
#ifdef H4_LOG
    fprintf(stderr,"attempt %d %zu %zu %zu\n",arm,n,cap-52,z);
#endif
    out[4]=KOLMO_MAX_VERSION;
    out[5]=(uint8_t)params->mode;
    out[11]=kmem_code((64u<<20));
    put64(out+12,n); put32(out+20,1); put32(out+24,(uint32_t)n);
    put32(out+32,(uint32_t)n);
    out[44]=z?C_BWT:C_STORE;
    if(!z){memcpy(out+52,p,n);z=n;}
    put32(out+36,(uint32_t)z+4);
    put32(out+40,blk_sum(p,n));
    put32(out+28,kolmo_crc32c(kolmo_crc32c(0,out,28),out+32,16));
    return (int64_t)z+52;
}
