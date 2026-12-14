/* SPDX-License-Identifier: Apache-2.0
 * Research-only P4B1 variant based on ../phase4b/frame.c.
 * Same wire decisions and API. See README.md for storage contracts. */
#include "frame.h"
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
    unsigned n,z,method,lag,primary,limit;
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
/* limit bounds this block's writable slice. Preserve the same fallback
 * decision at exact capacity, even when the attempt is truncated. */
static void emit(Block *b,const uint8_t *data,unsigned size) {
    if(size>b->limit) { b->failed=1; return; }
    memcpy(b->out,data,size);
    b->z=size;
}
static void residual(Block *b) {
    unsigned n=b->n;
    const uint8_t *stream=b->in;
    uint8_t *tmp=NULL;
    if(b->method!=STATIC) {
        /* A tight caller slice need only fit the winning compressed bytes. */
        if(b->limit<n && !(tmp=malloc(n))) { b->failed=1; return; }
        uint8_t *diff=tmp?tmp:b->out;
        if(b->method==MEAN) {
            for(unsigned i=0;i<n;i++) diff[i]=(uint8_t)(stream[i]-(i<3?0:avg(stream+i)));
        } else {
#ifdef P4E
            e4_delta(stream,diff,n);
#else
            diff[0]=stream[0];
            for(unsigned i=1;i<n;i++) diff[i]=(uint8_t)(stream[i]-stream[i-1]);
#endif
        }
        stream=diff;
    }
    size_t bound=kolmo_krans_bound(n);
    uint8_t *scratch=malloc(bound);
    size_t wrote=scratch?kolmo_krans_compress(stream,n,scratch,bound):0;
    if(!wrote) b->failed=1;
    else if(wrote<n) emit(b,scratch,(unsigned)wrote);
    free(scratch);
    free(tmp);
}
static int try_copy(const Block *b) {
    return b->auto_mode>=2 && !b->lag && b->n>=1024;
}
static void column(Block *b) {
    unsigned n=b->n,m=n;
    const uint8_t *src=b->in;
    uint8_t *tmp=NULL;
    if(try_copy(b)) {
        tmp=malloc(n);
        uint32_t *dict=calloc(DICT,sizeof *dict);
        if(!tmp || !dict) { free(dict); free(tmp); b->failed=1; return; }
        unsigned z=reduce(src,n,tmp,dict);
        free(dict);
        if(z && z+4<=n*7/8) {
            m=z;
            src=tmp;
        } else {
            free(tmp);
            tmp=NULL;
        }
    } else if(b->lag) {
        if(b->limit<n && !(tmp=malloc(n))) { b->failed=1; return; }
        uint8_t *diff=tmp?tmp:b->out;
        unsigned k=0;
        for(unsigned lane=0;lane<b->lag;lane++)
            for(unsigned i=lane;i<n;i+=b->lag)
                diff[k++]=(uint8_t)(src[i]-(i>=b->lag?src[i-b->lag]:0));
        src=diff;
    }
    if(m!=n && b->auto_mode>=3 && diffuse(src,m)) {
        b->method=COPIED;
        emit(b,src,m);
        free(tmp);
        return;
    }
    /* As in phase4b/sort.c's in-place transform, consume order[i] before
     * writing byte j <= i+1, strictly before order[i+1]. The source stays
     * disjoint, so the retained copy stream also survives a lost trial. */
    int32_t *order=malloc(sizeof *order*m);
    uint8_t *u=(uint8_t *)order;
    int32_t primary=0;
    if(!order || b4_forward(src,u,order,(int)m,LARGE,&primary,1)) b->failed=1;
    else if(m!=n) {
        unsigned cap=b->limit>4?b->limit-4:0;
        if(cap>m-1) cap=m-1;
        unsigned coded=cap?(unsigned)runs(u,NULL,m,b->out+4,NULL,cap):0;
        if(coded && coded+4<m) {
            b->method=COPIED_COLUMN;
            write32(b->out,m);
            b->z=coded+4;
        } else {
            b->method=COPIED;
            emit(b,src,m);
            primary=0;
        }
    } else b->z=(unsigned)runs(u,NULL,n,b->out,NULL,b->limit);
    b->primary=(unsigned)primary;
    free(order);
    free(tmp);
}
static void encode(void *ctx,int id,int worker) {
    (void)worker;
    Block *b=(Block *)ctx+id;
    if(b->method==STATIC || b->method==DELTA || b->method==MEAN) residual(b);
    else if(b->method==DIRECT_RUN)
        b->z=(unsigned)runs(b->in,NULL,b->n,b->out,NULL,b->limit);
    else if(b->method!=RAW) column(b);
    if(!b->failed && (!b->z || b->z>=b->n)) {
        b->method=RAW; b->lag=b->primary=0;
        emit(b,b->in,b->n);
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
        if(!b->failed && b->method==DELTA) {
#ifdef P4E
            e4_restore(b->out,n);
#else
            for(unsigned i=1;i<n;i++) b->out[i]=(uint8_t)(b->out[i]+b->out[i-1]);
#endif
        }
        return;
    }
    if(b->method==COPIED || b->method==COPIED_COLUMN) {
        /* prepare() checked the length before admission. Recycle links
         * for the expanding dictionary after the inverse returns. */
        unsigned m=b->method==COPIED?b->z:read32(b->in);
        const uint8_t *z=b->in;
        size_t d=DICT*sizeof(uint32_t);
        uint32_t *dict;
        if(b->method==COPIED_COLUMN) {
            size_t links=sizeof(int32_t)*(m+1),off=links>d?links:d;
            dict=malloc(off+m);
            if(!dict) { b->failed=1; return; }
            int32_t row=(int32_t)b->primary;
            uint8_t *t=(uint8_t *)dict+off;
            if(!runs(NULL,t,m,NULL,z+4,b->z-4) ||
               b4_inverse(t,t,(int32_t *)dict,(int)m,LARGE,&row,1)) b->failed=1;
            memset(dict,0,d);
            z=t;
        } else dict=calloc(DICT,sizeof *dict);
        if(b->failed || !dict || expand(z,m,b->out,n,dict)) b->failed=1;
        free(dict);
        return;
    }
    if(!runs(NULL,b->out,n,NULL,b->in,b->z)) { b->failed=1; return; }
    if(b->method==DIRECT_RUN) return;
    int32_t row=(int32_t)b->primary,*a=malloc(sizeof *a*(n+1));
    if(!a || b4_inverse(b->out,b->out,a,(int)n,LARGE,&row,1)) b->failed=1;
    if(!b->failed && b->lag) {
        /* Inverse is finished. Borrow its rank storage to transpose back. */
        uint8_t *t=memcpy(a,b->out,n);
        unsigned k=0;
        for(unsigned lane=0;lane<b->lag;lane++)
            for(unsigned i=lane;i<n;i+=b->lag) b->out[i]=(uint8_t)(t[k++]+(i>=b->lag?b->out[i-b->lag]:0));
    }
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
static size_t sort_bytes(size_t n) {
    size_t total=sizeof(int32_t)*n;
    if(n<=1) return total;
    total+=256*2*sizeof(int32_t)+(n+7)/8;
    for(size_t m=n/2;m>1;m/=2)
        total+=(m-1)*2*sizeof(int32_t)+(m+7)/8;
    return total;
}
static size_t encode_task(const Block *b) {
    size_t n=b->n;
    if(b->method==RAW || b->method==DIRECT_RUN) return 0;
    if(b->method==STATIC || b->method==MEAN || b->method==DELTA)
        return kolmo_krans_bound(n)+16*(n/8+2);
    size_t total=sort_bytes(n);
    if(try_copy(b)) {
        size_t dict=DICT*sizeof(uint32_t);
        size_t reduced=sort_bytes(n*7/8-4);
        size_t trial=n+(dict>reduced?dict:reduced);
        if(trial>total) total=trial;
    }
    return total;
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
    size_t largest[16]={0},tight=0;
    for(unsigned i=0,at=0;at<n;i++,at+=block) {
        Block *b=jobs+i;
        *b=(Block){.in=src+at,.n=n-at<block?(unsigned)n-at:block,.auto_mode=policy>=B4_AUTO?policy-B4_AUTO+1:0};
        b->method=b->auto_mode?choose(b->in,b->n,&b->lag,b->auto_mode):COLUMN;
        size_t cost=encode_task(b);
        reserve(largest,threads,cost);
        /* A separate residual buffer is needed only when even one raw
         * slice cannot fit. Such a slice always runs by itself. */
        if(b->lag || b->method==DELTA || b->method==MEAN)
            if(cost+b->n>tight) tight=cost+b->n;
    }
    size_t total=0;
    for(int j=0;j<threads;j++) total+=largest[j];
    return total>tight?total:tight;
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
    /* Place raw-sized slices in the caller's buffer, compacting only
     * after the whole group joins. If no raw slice fits, emit one block
     * into the remaining space with all output writes explicitly capped. */
    size_t z=start;
    for(unsigned i=0;i<count;) {
        unsigned end=i;
        size_t pos=z;
        while(end<count && jobs[end].n<=cap-pos) {
            jobs[end].out=out+pos;
            jobs[end].limit=jobs[end].n;
            pos+=jobs[end++].n;
        }
        if(end==i) {
            if(z==cap) return 0;
            jobs[i].out=out+z;
            jobs[i].limit=(unsigned)(cap-z);
            end++;
        }
        kolmo_par_for(threads,(int)(end-i),encode,jobs+i);
        for(;i<end;i++) {
            Block *b=jobs+i;
            if(b->failed || b->z>cap-z) return 0;
            uint8_t *p=out+HEADER+i*ENTRY;
            write32(p,b->z|(b->method<<24));
            write32(p+4,b->primary|(b->lag<<24));
            if(out+z!=b->out) memmove(out+z,b->out,b->z);
            z+=b->z;
        }
    }
    memcpy(out,"P4B1",4);
    write32(out+4,(unsigned)n);
    write32(out+8,block);
    write32(out+12,kolmo_crc32c(check(out,z),src,n));
    return z;
}
/* Compute the peak within one job. All P4B1 blocks are smaller than
 * the 24-bit inverse threshold, so no wide-rank copy is necessary. */
static size_t decode_task(const Block *b) {
    size_t n=b->n,dict=DICT*sizeof(uint32_t);
    if(b->method==COLUMN || b->method==DIFFERENCE) return 4*(n+1);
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
