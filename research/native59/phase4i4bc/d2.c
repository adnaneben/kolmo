/* SPDX-License-Identifier: Apache-2.0
 * Exposed development only. A complete little-endian, private KPD2 frame.
 * Independent of the stock grammar. The planner supplies admission. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static uint64_t get(const uint8_t *a,unsigned w) {
    uint64_t x=0;
    for(unsigned j=0;j<w;j++)x|=(uint64_t)a[j]<<(8*j);
    return x;
}
static void put(uint8_t *a,uint64_t x,unsigned w) {
    for(unsigned j=0;j<w;j++)a[j]=(uint8_t)(x>>(8*j));
}
static uint32_t crc(const uint8_t *s,size_t n) {
    uint32_t x=UINT32_MAX;
    for(size_t i=0;i<n;i++){
        x^=s[i];
        for(int j=0;j<8;j++)x=(x>>1)^((0u-(x&1))&0xedb88320u);
    }
    return ~x;
}
static uint64_t maskw(unsigned w){return UINT64_MAX>>(64-8*w);}
static uint64_t zz(uint64_t x,unsigned w){
    x&=maskw(w);
    return ((x<<1)^(0-(x>>(8*w-1))))&maskw(w);
}
static uint64_t unzz(uint64_t x){return (x>>1)^(0-(x&1));}
static size_t writev(uint8_t *p,uint64_t x){
    size_t n=0;
    do{
        uint8_t b=x&127; x>>=7;
        if(p)p[n]=(uint8_t)(b+(x?128:0));
        n++;
    }while(x);
    return n;
}
static int readv(const uint8_t **p,const uint8_t *end,uint64_t *x){
    *x=0;
    for(unsigned i=0;i<=63 && *p<end;i+=7){
        unsigned b=*(*p)++;
        if(i==63 && b>1)return 0;
        *x|=(uint64_t)(b&127)<<i;
        if(b<128)return i==0 || b;
    }
    return 0;
}
static uint64_t pred(const uint8_t *s,unsigned i,unsigned w,unsigned p,unsigned q){
    return get(s+(i-p)*w,w)+get(s+(i-q)*w,w)-get(s+(i-p-q)*w,w);
}
typedef struct {unsigned w,p,q,m; size_t price[3];} model;
static uint64_t resid(const uint8_t *src,unsigned i,unsigned w,unsigned p,unsigned q){
    return (get(src+i*w,w)-pred(src,i,w,p,q))&maskw(w);
}
/* Compare reproducible code lengths arithmetically. No speculative output. */
static model fit(const uint8_t *s,unsigned n){
    model best={0};
    for(unsigned w=2;w<=8;w*=2){
        if(n%w)continue;
        unsigned count=n/w;
        for(unsigned q=1;q<=8;q++)for(unsigned p=q;p<=64;p++){
            unsigned k=p+q;
            /* Stop after the fourth miss over 24 samples. Never assume a
               clean prefix proves a model for the rest of the input. */
            unsigned misses=0;
            for(unsigned j=0;j<24 && misses<4;j++)
                misses+=resid(s,k+(count-1-k)*j/23,w,p,q)!=0;
            if(misses>=4)continue;
            size_t base=28+w*k;
            if(best.w && best.price[0]<=base)continue;
            size_t a=28+q*w;
            for(unsigned i=q;i<k;i++)a+=writev(NULL,zz(get(s+i*w,w)-get(s+(i-q)*w,w),w));

            unsigned m=0,at=k;
            size_t extras=0;
            for(unsigned i=k;i<count;i++){
                uint64_t x=resid(s,i,w,p,q);
                if(!x)continue;
                if(++m>count/128)break;
                extras+=writev(NULL,i-at)+writev(NULL,zz(x,w));
                at=i+1;
            }
            if(m>count/128)continue;
            size_t cost=base+(w+4)*m;
            a=a-4+writev(NULL,m);
            if(a>=base || cost<base+extras || (best.w && best.price[0]<=cost))continue;
            best=(model){w,p,q,m,{cost,base+extras,a+extras}};
        }
    }
    return best;
}
/* Keep the caller's scratch cap fixed and charge the fast probe separately. */
extern size_t kolmo_klzh2_compress(const uint8_t*,size_t,uint8_t*,size_t,int);
static _Thread_local size_t stats[5];
size_t d2_stat(int i){return i>=0&&i<5?stats[i]:0;}
void d2_reset(void){memset(stats,0,sizeof stats);}
int64_t d2_encode(const uint8_t *s,size_t n,uint8_t *dst,size_t cap,int l){
    if(l<8||l>10||n<4096||n>(1u<<20)||(n&1))return 0;
    stats[0]++;
    /* Reject a short constant prefix, including flat runs. */
    unsigned different=0;
    for(unsigned i=8;i<128;i++)different+=s[i]!=s[i-8];
    if(different<6)return 0;
    model b=fit(s,(unsigned)n);
    if(!b.w)return 0;
    stats[1]=b.price[0];stats[2]=b.price[1];stats[3]=b.price[2];
    if(cap<2*n+4096)return -3;
    size_t probe=kolmo_klzh2_compress(s,n,dst,cap,1);
    stats[4]=probe;
    if(probe<8*b.price[0] || probe>=n)return 0;
    unsigned w=b.w,k=b.p+b.q;
    size_t z=b.price[l-8],cur=24;
    memcpy(dst,"KPD2",4);dst[4]=w;dst[5]=b.p;dst[6]=b.q;dst[7]=(uint8_t)l;
    put(dst+8,n,4);
    if(l==10){
        put(dst+12,z,4);put(dst+16,crc(s,n),4);cur=20+writev(dst+20,b.m);
    }else{
        put(dst+12,b.m,4);put(dst+16,z,4);put(dst+20,crc(s,n),4);
    }
    for(unsigned i=0;i<k;i++){
        if(l==10 && i>=b.q)
            cur+=writev(dst+cur,zz(get(s+i*w,w)-get(s+(i-b.q)*w,w),w));
        else {memcpy(dst+cur,s+i*w,w);cur+=w;}
    }
    unsigned at=k;
    for(unsigned i=k;i<n/w;i++){
        uint64_t v=resid(s,i,w,b.p,b.q);
        if(!v)continue;
        if(l==8){put(dst+cur,i,4);put(dst+cur+4,v,w);cur+=4+w;}
        else {cur+=writev(dst+cur,i-at);cur+=writev(dst+cur,zz(v,w));}
        at=i+1;
    }
    if(cur+4!=z)return -1;
    put(dst+cur,crc(dst,cur),4);
    return (int64_t)z;
}
/* The caller stages output until success. Input and output never overlap. */
int64_t d2_decode(const uint8_t *src,size_t z,uint8_t *dst,size_t cap,uint64_t mem){
    if(mem<65536)return -12;
    if(z<28 || z>(1u<<20) || memcmp(src,"KPD2",4) || get(src+(src[7]==10?12:16),4)!=z ||
       get(src+z-4,4)!=crc(src,z-4))return -1;
    unsigned w=src[4],p=src[5],q=src[6],l=src[7],k=p+q;
    unsigned n=(unsigned)get(src+8,4),m=(unsigned)get(src+12,4);
    const uint8_t *s=src+24,*end=src+z-4;
    if(l==10){
        uint64_t a;
        s=src+20;
        if(!readv(&s,end,&a) || a>UINT32_MAX)return -1;
        m=(unsigned)a;
    }
    if((w!=2&&w!=4&&w!=8)||q<1||q>8||p<q||p>64||l<8||l>10||
       n<4096||n>(1u<<20)||n%w||n>cap||m>n/w/128)return -1;
    for(unsigned i=0;i<k;i++){
        if(l==10 && i>=q){
            uint64_t x;
            if(!readv(&s,end,&x)||x>maskw(w))return -1;
            put(dst+i*w,unzz(x)+get(dst+(i-q)*w,w),w);
        }else{
            if((size_t)(end-s)<w)return -1;
            memcpy(dst+i*w,s,w);s+=w;
        }
    }
    unsigned i=k;
    for(unsigned j=0;j<m;j++){
        uint64_t v,gap;
        if(l==8){
            if((size_t)(end-s)<4+w||get(s,4)<i)return -1;
            gap=get(s,4)-i;v=get(s+4,w);s+=4+w;
        }else{
            if(!readv(&s,end,&gap)||!readv(&s,end,&v)||v>maskw(w))return -1;
            v=unzz(v);
        }
        if(!v||gap>=n/w-i)return -1;
        unsigned last=i+(unsigned)gap;
        for(;i<=last;i++)put(dst+i*w,pred(dst,i,w,p,q)+(i==last?v:0),w);
    }
    if(s!=end)return -1;
    for(;i<n/w;i++)put(dst+i*w,pred(dst,i,w,p,q),w);
    return get(src+(l==10?16:20),4)==crc(dst,n)?(int64_t)n:-1;
}
