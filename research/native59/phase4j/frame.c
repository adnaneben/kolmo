/* CLAUDE 2026-12-17: copied from research/native59/phase4b/frame.c at commit e998066d
 * (Codex, Phase 4B, P4B1) into phase4j, Claude's performance work on P4B1.
 * Unchanged unless a CLAUDE 2026-12-17 comment below says otherwise. */
/* SPDX-License-Identifier: Apache-2.0 */
#include "frame.h"
/* CLAUDE 2026-12-17: "runs.h" is now phase4j/runs.h, the faster run coder with the same bytes; its entry
 * point is runs_fast(), called below wherever Codex called runs(). */
#include "runs.h"
#include "copy.h"
#include "algo/par.h"
#include "algo/krans.h"
#include <pthread.h>
#include "arch/x86_64/crc32c_sse42.c"
#include "arch/aarch64/crc32c_arm.c"
#include "arch/crc32c.c"

static uint32_t read32(const uint8_t *p) {
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static void write32(uint8_t *p,uint32_t x) {
    for(int i=0;i<4;i++) p[i]=(uint8_t)(x>>(8*i));
}
typedef struct {
    const uint8_t *in;
    uint8_t *out;
    unsigned n,z,method,lag,primary;
    int auto_mode,failed;
} Block;
enum { HEADER=16, ENTRY=8, SMALL=1<<20, LARGE=1<<22, MAX_BLOCKS=B4_MAX/SMALL };

/* Sample adjacent pairs and a small dyadic lag grid. Compare the number
 * of equal-adjacent bytes to the count expected under independence.
 * Probe positions are staggered across byte lanes to avoid stride aliasing. */
static uint8_t avg(const uint8_t *p) {
    return (uint8_t)((p[-3]+p[-2]+p[-1]+1)/3);
}
static unsigned choose(const uint8_t *x,unsigned n,unsigned *lag,int predict) {
    if(n<64) return RAW;
    unsigned joint[16][16]={{0}},left[16]={0},right[16]={0};
    unsigned h[256]={0},near[6]={0},close[6]={0};
    unsigned distance=0;
    uint64_t sq[2]={0};
    unsigned samples=n-32<4096?n-32:4096;
    for(unsigned i=0;i<samples;i++) {
        unsigned at=32+(unsigned)((uint64_t)i*(n-32)/samples);
        if(at+31<n && n-32>=samples*32) at+=i&31;
        h[x[at]]++;
        uint8_t delta=(uint8_t)(x[at]-x[at-1]);
        unsigned mag=delta<128?delta:256-delta;
        distance+=mag;
        if(predict>=4) {
            uint8_t diff=(uint8_t)(x[at]-avg(x+at));
            unsigned alt=diff<128?diff:256-diff;
            sq[0]+=mag*mag; sq[1]+=alt*alt;
        }
        unsigned a=x[at-1]&15,b=x[at]&15;
        joint[a][b]++; left[a]++; right[b]++;
        for(int j=0;j<6;j++) {
            uint8_t d=(uint8_t)(x[at]-x[at-(1u<<j)]);
            near[j]+=!d;
            close[j]+=(uint8_t)(d+1)<=2;
        }
    }
    if(near[0]*32>31*samples) return DIRECT_RUN;
    unsigned best=0,collisions=0,live=0;
    for(int j=0;j<256;j++) { collisions+=h[j]*(h[j]-!!h[j]); live+=!!h[j]; }
    for(int j=1;j<6;j++) if(close[j]>close[best]) best=j;
    if(close[best]*4>samples && close[best]*2>3*close[0] &&
        near[best]*samples>collisions+samples*samples/16) {
        *lag=1u<<best;
        return DIFFERENCE;
    }
    if(predict>=3 && live>=96 && samples>=1024 && distance<=12*samples)
        return sq[1]<sq[0]?MEAN:DELTA;
    if(live<64 && samples>=1024) {
        uint64_t variation=0;
        for(unsigned a=0;a<16;a++) for(unsigned b=0;b<16;b++) {
            unsigned observed=samples*joint[a][b],expected=left[a]*right[b];
            variation+=observed>expected?observed-expected:expected-observed;
        }
        if(variation*5<(uint64_t)samples*samples) return STATIC;
    }
    return COLUMN;
}
static int diffuse(const uint8_t *x,unsigned n) {
    if(n<4096) return 0;
    unsigned hist[256]={0},sum=0;
    for(uint64_t i=0;i<4096;i++) sum+=1+2*hist[x[(i*n)>>12]]++;
    return sum<74000;
}
static void encode(void *ctx,int id,int worker) {
    (void)worker;
    Block *b=(Block *)ctx+id;
    unsigned n=b->n;
    if(b->method==STATIC || b->method==DELTA || b->method==MEAN) {
        size_t bound=kolmo_krans_bound(n);
        uint8_t *scratch=malloc(bound);
        if(!scratch) { b->failed=1; return; }
        const uint8_t *stream=b->in;
        if(b->method==MEAN) {
            for(unsigned i=0;i<n;i++) b->out[i]=(uint8_t)(stream[i]-(i<3?0:avg(stream+i)));
            stream=b->out;
        } else if(b->method==DELTA) {
            b->out[0]=stream[0];
            for(unsigned i=1;i<n;i++) b->out[i]=(uint8_t)(stream[i]-stream[i-1]);
            stream=b->out;
        }
        size_t wrote=kolmo_krans_compress(stream,n,scratch,bound);
        if(!wrote) b->failed=1;
        if(wrote<n) { memcpy(b->out,scratch,wrote); b->z=(unsigned)wrote; }
        free(scratch);
    } else if(b->method==DIRECT_RUN) {
        b->z=(unsigned)runs_fast(b->in,NULL,n,b->out,NULL,n); /* CLAUDE 2026-12-17: was runs() */
    } else if(b->method!=RAW) {
        int32_t *order=malloc(4*(size_t)n);
        uint8_t *u=malloc(n);
        if(!order || !u) { free(order); free(u); b->failed=1; return; }
        const uint8_t *src=b->in;
        unsigned m=n;
        if(b->auto_mode>=2 && !b->lag && n>=1024) {
            uint32_t *dict=calloc(DICT,sizeof *dict);
            if(!dict) { b->failed=1; free(order); free(u); return; }
            /* CLAUDE 2026-12-17 C7: reduce() stops once its output can no longer pass the test below
             * (z+4<=n*7/8; n>=1024 here, so n*7/8-4 does not wrap); it then returns 0, as for "no gain". */
            unsigned z=reduce(src,n,u,dict,n*7/8-4);
            free(dict);
            if(z && z+4<=n*7/8) {
                m=z;
                memcpy(b->out,u,m);
                src=b->out;
                if(b->auto_mode>=3 && diffuse(src,m)) {
                    free(order); free(u);
                    b->method=COPIED; b->z=m;
                    return;
                }
            }
        }
        if(b->lag) {
            unsigned k=0;
            for(unsigned lane=0;lane<b->lag;lane++)
                for(unsigned i=lane;i<n;i+=b->lag) u[k++]=(uint8_t)(src[i]-(i>=b->lag?src[i-b->lag]:0));
            src=u;
        }
        int32_t primary=0;
        if(b4_forward(src,u,order,(int)m,LARGE,&primary,1)) b->failed=1;
        free(order);
        if(!b->failed && m!=n) {
            /* Keep the reduced bytes in out while trying the entropy stage
             * once in separate storage. The fallback never sorts again. */
            uint8_t *alt=malloc(m);
            if(!alt) { b->failed=1; free(u); return; }
            unsigned coded=(unsigned)runs_fast(u,NULL,m,alt,NULL,m); /* CLAUDE 2026-12-17: was runs() */
            if(coded && coded+4<m) {
                b->method=COPIED_COLUMN;
                write32(b->out,m);
                memcpy(b->out+4,alt,coded);
                b->z=coded+4;
            } else {
                b->method=COPIED; b->z=m; primary=0;
            }
            free(alt);
        } else if(!b->failed) b->z=(unsigned)runs_fast(u,NULL,n,b->out,NULL,n); /* CLAUDE 2026-12-17: was runs() */
        b->primary=(unsigned)primary;
        free(u);
    }
    if(!b->z || b->z>=n) {
        b->method=RAW; b->lag=b->primary=0;
        memcpy(b->out,b->in,n);
        b->z=n;
    }
}
static void decode(void *ctx,int id,int worker) {
    (void)worker;
    Block *b=(Block *)ctx+id;
    unsigned n=b->n;
    if(b->method==RAW) { memcpy(b->out,b->in,n); return; }
    if(b->method==STATIC || b->method==DELTA || b->method==MEAN) {
        b->failed=kolmo_krans_decompress(b->in,b->z,b->out,n)!=0;
        if(!b->failed && b->method==MEAN)
            for(unsigned i=3;i<n;i++) b->out[i]=(uint8_t)(b->out[i]+avg(b->out+i));
        if(!b->failed && b->method==DELTA)
            for(unsigned i=1;i<n;i++) b->out[i]=(uint8_t)(b->out[i]+b->out[i-1]);
        return;
    }
    if(b->method==COPIED || b->method==COPIED_COLUMN) {
        unsigned m=b->method==COPIED?b->z:read32(b->in);
        uint8_t *t=NULL;
        const uint8_t *z=b->in;
        if(!m || m+4>n*7/8 || m>n) { b->failed=1; return; }
        if(b->method==COPIED_COLUMN) {
            int32_t row=(int32_t)b->primary,*a=malloc(4*((size_t)m+1));
            t=malloc(m); /* CLAUDE 2026-12-17: runs_fast() below was runs() */
            if(!a || !t || !runs_fast(NULL,t,m,NULL,z+4,b->z-4) ||
               b4_inverse(t,t,a,(int)m,LARGE,&row,1)) b->failed=1;
            free(a);
            z=t;
        }
        uint32_t *dict=calloc(DICT,sizeof *dict);
        if(b->failed || !dict || expand(z,m,b->out,n,dict)) b->failed=1;
        free(dict); free(t);
        return;
    }
    if(!runs_fast(NULL,b->out,n,NULL,b->in,b->z)) { b->failed=1; return; } /* CLAUDE 2026-12-17: was runs() */
    if(b->method==DIRECT_RUN) return;
    int32_t row=(int32_t)b->primary,*a=malloc(4*((size_t)n+1));
    uint8_t *t=b->lag?malloc(n):b->out;
    if(!a || !t || b4_inverse(b->out,t,a,(int)n,LARGE,&row,1)) b->failed=1;
    if(!b->failed && b->lag) {
        unsigned k=0;
        for(unsigned lane=0;lane<b->lag;lane++)
            for(unsigned i=lane;i<n;i+=b->lag) b->out[i]=(uint8_t)(t[k++]+(i>=b->lag?b->out[i-b->lag]:0));
    }
    if(b->lag) free(t);
    free(a);
}
size_t b4_bound(size_t n) {
    return n>B4_MAX?0:HEADER+n+ENTRY*((n+SMALL-1)/SMALL);
}
static uint32_t check(const uint8_t *p,size_t z) {
    return kolmo_crc32c(kolmo_crc32c(0,p,12),p+HEADER,z-HEADER);
}
/* At each recursive sorter level the reduced length at most halves.
 * There are fewer classes than reduced suffixes whenever recursion occurs.
 * Count both integer buckets and round each type bitmap separately. */
static size_t encode_task(const Block *b) {
    size_t n=b->n;
    if(b->method==RAW || b->method==DIRECT_RUN) return 0;
    /* KRANS uses eight equal streams of two-byte words. */
    if(b->method==STATIC || b->method==MEAN || b->method==DELTA)
        return kolmo_krans_bound(n)+16*(n/8+2);
    /* CLAUDE 2026-12-17: phase4j/sort.c keeps two bitmaps per level, types and boundaries, each in whole
     * 64-bit words: 2*8*ceil(m/64) bytes where Codex's sorter kept one byte bitmap of (m+7)/8. This is the
     * memory defect of the sort_fast.c probe (its boundary bitmap was not counted); counting it keeps
     * b4_encode_heap() an upper bound and b4_pack_limited()'s budget refusal exact. Costs about n/8 more
     * bytes per level than Codex's bound (about 1 MiB more for a 4 MiB block, summed over the levels). */
    size_t sorter=256*2*sizeof(int32_t)+2*8*((n+63)/64);
    for(size_t m=n/2;m>1;m/=2)
        sorter+=(m-1)*2*sizeof(int32_t)+2*8*((m+63)/64);
    size_t extra=b->auto_mode>=2 && !b->lag && n>=1024 ? DICT*sizeof(uint32_t) : 0;
    return 5*n+(sorter>extra?sorter:extra);
}
/* At most one job per worker. Keep the largest costs, including ties. */
static void reserve(size_t largest[16],int threads,size_t cost) {
    for(int j=0;j<threads && cost;j++) if(cost>largest[j]) {
        size_t swap=largest[j]; largest[j]=cost; cost=swap;
    }
}
static size_t plan_encode(const uint8_t *src,size_t n,int policy,int threads,Block *jobs) {
    if(!src || n>B4_MAX || (unsigned)policy>B4_MEAN || threads<1 || threads>16) return SIZE_MAX;
    unsigned block=policy==B4_SMALL?SMALL:LARGE;
    size_t largest[16]={0};
    for(unsigned i=0,at=0;at<n;i++,at+=block) {
        Block *b=jobs+i;
        *b=(Block){.in=src+at,.n=n-at<block?(unsigned)n-at:block,.auto_mode=policy>=B4_AUTO?policy-B4_AUTO+1:0};
        b->method=b->auto_mode?choose(b->in,b->n,&b->lag,b->auto_mode):COLUMN;
        reserve(largest,threads,encode_task(b));
    }
    size_t total=n?n:1;
    for(int j=0;j<threads;j++) total+=largest[j];
    return total;
}
size_t b4_encode_heap(const uint8_t *src,size_t n,int policy,int threads) {
    Block jobs[MAX_BLOCKS];
    return plan_encode(src,n,policy,threads,jobs);
}
size_t b4_pack(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads) {
    return b4_pack_limited(src,n,out,cap,policy,threads,SIZE_MAX);
}
size_t b4_pack_limited(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads,size_t budget) {
    Block jobs[MAX_BLOCKS];
    size_t need=plan_encode(src,n,policy,threads,jobs);
    if(!src || !out || cap<HEADER || need==SIZE_MAX || need>budget) return 0;
    unsigned block=policy==B4_SMALL?SMALL:LARGE;
    unsigned count=(unsigned)((n+block-1)/block);
    size_t start=HEADER+count*ENTRY;
    if(cap<start) return 0;
    uint8_t *tmp=malloc(n?n:1);
    if(!tmp) return 0;
    for(unsigned i=0;i<count;i++) jobs[i].out=tmp+i*block;
    kolmo_par_for(threads,(int)count,encode,jobs);
    size_t z=start;
    memcpy(out,"P4B1",4);
    write32(out+4,(unsigned)n);
    write32(out+8,block);
    for(unsigned i=0;i<count;i++) {
        Block *b=jobs+i;
        if(b->failed || b->z>cap-z) { free(tmp); return 0; }
        uint8_t *p=out+HEADER+i*ENTRY;
        write32(p,b->z|(b->method<<24));
        write32(p+4,b->primary|(b->lag<<24));
        memcpy(out+z,b->out,b->z);
        z+=b->z;
    }
    free(tmp);
    write32(out+12,kolmo_crc32c(check(out,z),src,n));
    return z;
}
/* Compute the peak within one job. All P4B1 blocks are smaller than
 * the 24-bit inverse threshold, so no wide-rank copy is necessary. */
static size_t decode_task(const Block *b) {
    size_t n=b->n,dict=DICT*sizeof(uint32_t);
    if(b->method==COLUMN || b->method==DIFFERENCE) return 4*(n+1)+(b->lag?n:0);
    if(b->method==COPIED || b->method==COPIED_COLUMN) {
        size_t m=b->method==COPIED?b->z:read32(b->in);
        if(!m || m>n || m+4>n*7/8) return SIZE_MAX;
        if(b->method==COPIED) return dict;
        size_t links=4*(m+1);
        return m+(links>dict?links:dict);
    }
    return 0;
}
static int prepare(const uint8_t *src,size_t z,size_t n,int threads,Block *jobs,size_t *need) {
    if(!src || n>B4_MAX || z<HEADER || z>b4_bound(n) || threads<1 || threads>16 ||
       memcmp(src,"P4B1",4) || read32(src+4)!=n) return -1;
    unsigned block=read32(src+8);
    if(block!=SMALL && block!=LARGE) return -1;
    unsigned count=(unsigned)((n+block-1)/block);
    size_t pos=HEADER+count*ENTRY;
    if(z<pos) return -1;
    size_t largest[16]={0};
    for(unsigned i=0;i<count;i++) {
        const uint8_t *p=src+HEADER+i*ENTRY;
        unsigned at=i*block,raw=n-at<block?(unsigned)n-at:block;
        unsigned len=read32(p)&0xffffff,mode=p[3],row=read32(p+4)&0xffffff,lag=p[7];
        if(!len || len>z-pos || mode>MEAN || (mode==COPIED_COLUMN && len<9) || (mode==RAW?len!=raw:len>=raw)) return -1;
        if((mode==COLUMN || mode==DIFFERENCE || mode==COPIED_COLUMN)?(!row || row>raw):row!=0) return -1;
        if(mode==DIFFERENCE?(!lag || lag>32 || (lag&(lag-1))):lag!=0) return -1;
        jobs[i]=(Block){.in=src+pos,.n=raw,.z=len,.method=mode,.lag=lag,.primary=row};
        size_t cost=decode_task(&jobs[i]);
        if(cost==SIZE_MAX) return -1;
        reserve(largest,threads,cost);
        pos+=len;
    }
    if(pos!=z) return -1;
    *need=0;
    for(int j=0;j<threads;j++) *need+=largest[j];
    return (int)count;
}
size_t b4_decode_heap(const uint8_t *src,size_t z,size_t n,int threads) {
    Block jobs[MAX_BLOCKS];
    size_t need;
    return prepare(src,z,n,threads,jobs,&need)<0?SIZE_MAX:need;
}
int b4_unpack(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads) {
    return b4_unpack_limited(src,z,out,n,threads,SIZE_MAX);
}
int b4_unpack_limited(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads,size_t budget) {
    Block jobs[MAX_BLOCKS];
    size_t need;
    int count=prepare(src,z,n,threads,jobs,&need);
    if(!out || count<0 || need>budget) return -1;
    uint8_t *cursor=out;
    for(int i=0;i<count;i++) { jobs[i].out=cursor; cursor+=jobs[i].n; }
    kolmo_par_for(threads,count,decode,jobs);
    for(int i=0;i<count;i++) if(jobs[i].failed) return -1;
    return read32(src+12)==kolmo_crc32c(check(src,z),out,n)?0:-1;
}
