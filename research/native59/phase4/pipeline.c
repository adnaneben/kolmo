/* SPDX-License-Identifier: Apache-2.0
 * N4 research fork of our frozen Phase 3 pipeline. Standalone binary only. */
#include "parallel.h"
#include "integrity.h"
#include "model/copies.h"
#include "model/lagans.h"
#include "inverse/inverse.h"
#include "filters.h"
#include "sort/sort.h"
#include "model/model.h"
#include "../rank.h"
#include "../compact.h"
#include "klzp/klzp.h"
#include "krange/krange.h"
#include <string.h>

static size_t max2(size_t a,size_t b) { return a>b?a:b; }
static size_t bound(size_t n) { return n>P3_LIMIT-9?P3_LIMIT:n+9; }
/* In automatic mode only inputs shorter than 7/8 (inclusive) enter
 * a sort with both a live filtered input and a column. The record
 * transform always goes directly to independent entropy lanes. */
static size_t shorter(size_t n) { return 7*n/8; }
static size_t core(size_t n) {
    return max2(p3_model_bytes(),p3_sort_bytes((uint32_t)n));
}
size_t p3_auto_enc_bytes(size_t n) {
    if (n>P3_LIMIT) return SIZE_MAX;
    if (!n) return 0;
    size_t m=shorter(n);
    return max2(bound(n)+p3_hash_bytes(n),max2(core(n)+n,core(m)+2*m));
}
size_t p3_auto_dec_bytes(size_t n) {
    if (n>P3_LIMIT) return SIZE_MAX;
    if (!n) return 0;
    size_t m=shorter(n);
    return max2(bound(n),max2(4*n,max2(4*m,p3_model_bytes())+m));
}
size_t p3_enc_bytes(size_t n) {
    if (n>P3_LIMIT) return SIZE_MAX;
    if (!n) return 0;
    size_t m=bound(n);
    size_t pre=max2(klzp_bytes(n),p3_hash_bytes(n));
    size_t core=max2(p3_model_bytes(),p3_sort_bytes((uint32_t)m));
    return m+max2(pre,core+m);
}
size_t p3_dec_bytes(size_t n) {
    if (n>P3_LIMIT) return SIZE_MAX;
    if (!n) return 0;
    size_t m=bound(n);
    return max2(p3_sampled_dec_bytes(n),m+max2(4*m,max2(klzp_bytes(n),p3_model_bytes())));
}
static void put32(uint8_t *p,size_t v) {
    for (unsigned j=0;j<4;j++) p[j]=(uint8_t)(v>>(j*8));
}
static uint32_t get32(const uint8_t *p) {
    uint32_t v=0;
    for (unsigned j=0;j<4;j++) v|=(uint32_t)p[j]<<(j*8);
    return v;
}
static int valid(void *w,size_t b,size_t need) {
    return need!=SIZE_MAX && b>=need && (!need || (w && !((uintptr_t)w&7)));
}
static int log_ok(unsigned k) { return !k || (k>=14 && k<=22); }

/* The rANS lane variant keeps the filter description and partial record
 * verbatim. Each lane has an explicit length and raw fallback. */
static int planes(int decode,const uint8_t *src,size_t len,uint8_t *dst,size_t cap,
                  size_t n,size_t *written) {
    if (!len) return -1;
    unsigned step=src[0];
    if (step<2 || step>64 || (step&(step-1)) || step>n) return -1;
    size_t rows=n/step,h=1+(step+7)/8;
    if (len<h || cap<h || (decode?cap:len)!=n+h) return -1;
    memcpy(dst,src,h);
    size_t i=h,j=h;
    for (unsigned lane=0;lane<step;lane++) {
        if (decode) {
            if (len-i<4) return -1;
            size_t k=get32(src+i);
            i+=4;
            if (!k || k>rows || k>len-i) return -1;
            if (k==rows) memcpy(dst+j,src+i,k);
            else if (krans_decode(src+i,k,dst+j,rows)) return -1;
            i+=k; j+=rows;
        } else {
            if (cap-j<4) return -1;
            j+=4;
            size_t k=0,limit=cap-j<rows?cap-j:rows-1;
            if (krans_encode(src+i,rows,dst+j,limit,&k)) {
                if (cap-j<rows) return -1;
                k=rows;
                memcpy(dst+j,src+i,k);
            }
            put32(dst+j-4,k);
            j+=k; i+=rows;
        }
    }
    if (len-i!=n%step || cap-j<n%step) return -1;
    memcpy(dst+j,src+i,n%step);
    *written=j+n%step;
    return 0;
}

#include "parts.h"

static int encode_parts(kolmo_crew *crew,int workers,const uint8_t *src,size_t m,uint8_t *out,size_t cap,size_t *size,
                        void *work,size_t bytes,unsigned coder,unsigned shift) {
    int fast=parts(crew,workers,1,src,cap,out,m,size,work,bytes,coder,shift);
    if(fast!=1) return fast;
    size_t chunk=shift?((size_t)1<<shift):m,used=0;
    for (size_t i=0;i<m;i+=chunk) {
        size_t n=m-i<chunk?m-i:chunk,k;
        if (shift) {
            if (cap-used<4) return -1;
            used+=4;
        }
        int rc=coder==2?rank_pack(src+i,n,out+used,cap-used,&k):
            p3_model_encode(src+i,n,out+used,cap-used,&k,work,bytes,coder);
        if (rc || !k || k>cap-used) return -1;
        if (shift) put32(out+used-4,k);
        used+=k;
    }
    *size=used;
    return 0;
}
static int decode_parts(kolmo_crew *crew,int workers,const uint8_t *src,size_t len,uint8_t *out,size_t m,
                        void *work,size_t bytes,unsigned coder,unsigned shift) {
    int fast=parts(crew,workers,0,src,len,out,m,NULL,work,bytes,coder,shift);
    if(fast!=1) return fast;
    size_t chunk=shift?((size_t)1<<shift):m,used=0;
    for (size_t i=0;i<m;i+=chunk) {
        size_t n=m-i<chunk?m-i:chunk,k=len;
        if (shift) {
            if (len-used<4) return -1;
            k=get32(src+used); used+=4;
        }
        if (!k || k>len-used) return -1;
        int rc=coder==2?rank_unpack(src+used,k,out+i,n):
            p3_model_decode(src+used,k,out+i,n,work,bytes,coder);
        if (rc) return -1;
        used+=k;
    }
    return used==len?0:-1;
}

/* In one-pass mode avoid spending a transform on a near-uniform sample.
 * This policy is an ablation. No thresholds are promoted into routing. */
static int diffuse(const uint8_t *src,size_t n) {
    unsigned bins[256]={0},pairs=0;
    if (n<2048) return 0;
    for (unsigned i=0;i<2048;i++) pairs+=bins[src[i]]++;
    return pairs<24000;
}
enum { SPARSE, ORIGINAL, GUARDED };
#if defined(P4_KEEP_STATIC)
#define DEFAULT_POLICY GUARDED
#elif defined(P4_ORIGINAL_COPIES)
#define DEFAULT_POLICY ORIGINAL
#else
#define DEFAULT_POLICY SPARSE
#endif
static int pack(unsigned policy,const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written,
            void *work,size_t bytes,unsigned f,unsigned c,unsigned log,int sample,kolmo_crew *crew,int workers) {
    if (!written) return -1;
    *written=0;
    if(workers<1) return -1;
    int automatic=f==4;
    size_t need=automatic?p3_auto_enc_bytes(n):p3_enc_bytes(n);
    if (!dst || (n&&!src) || cap<P3_HEADER || !valid(work,bytes,need) ||
        f>4 || c>7 || !log_ok(log)) return -1;
    uint8_t *payload=dst+P3_HEADER;
    size_t m=n,z=n;
    uint32_t p=0;
    size_t extra=0;
    if (n>0) {
        size_t scratch=need-bound(n);
        uint8_t *w=work,*pre=w+scratch;
        const uint8_t *text=src;
        if (f==4 || f==1) {
            size_t t=policy==SPARSE?p4_copies(src,n,pre,w):p3_copies(src,n,pre,w);
            if (t && (f==1 || t<=shorter(n))) { f=1; m=t; }
            else f=f==4?2:0;
        }
        if (f==2) {
            unsigned step=p3_period(src,n);
            if (step && n<=P3_LIMIT-9) m=p3_lanes(src,n,pre,step);
            else f=0;
        }
        if (f==3 && klzp_encode_work(src,n,pre,n,&m,w,scratch)) { f=0; m=n; }
        if (f) text=pre;
        if (automatic && f==2) c=6;
        if (c==5 || c==7) c=f==2?6:diffuse(text,m)?(c==7?8:3):(c==5?1:0);
        if (c==6 && f!=2) c=3;
        if (c>2 || (log && m<=((size_t)1<<log))) log=0;
        size_t limit=cap-P3_HEADER<n?cap-P3_HEADER:n-1;
        int rc;
        if (c==6) rc=planes(0,text,m,payload,limit,n,&z);
        else if (c==4) {
            rc=m>limit;
            if (!rc) { memcpy(payload,text,m); z=m; }
        } else if (c==8) {
            rc=p4_ans_encode(text,m,payload,limit,&z);
            if(policy==GUARDED) {
                /* Compare only the two direct entropy streams. The hash workspace has
                 * expired, and scratch excludes the live prefilter at the arena tail.
                 * Both competitors use the same caller cap. On ties keep static. */
                size_t k=0;
                if(scratch<limit) return -1;
                if(!krans_encode(text,m,w,limit,&k) && (rc || k<=z)) {
                    memcpy(payload,w,k);
                    z=k; c=3; rc=0;
                }
            }
        } else if (c==3) rc=krans_encode(text,m,payload,limit,&z);
        else {
            /* Move only when the prefilter and sort cannot both fit
             * their worst-case lengths. Identity has no live prefilter. */
            if (!f) scratch=need;
            else if (scratch<m+core(m)) {
                scratch=need-m;
                memmove(w+scratch,pre,m);
                text=w+scratch;
            }
            uint8_t *col=w+scratch-m;
            if (sample && m>p3_row_step((uint32_t)m)) {
                uint32_t rows[64],step=p3_row_step((uint32_t)m);
                size_t count=p3_row_count((uint32_t)m,step);
                if (count>64 || p3_sort_sampled(text,(uint32_t)m,col,step,rows,count,
                                                w,scratch-m)) return -1;
                p=rows[0];
                extra=4*(count-1);
                if (limit>=extra)
                    for (size_t i=1;i<count;i++) put32(payload+4*(i-1),rows[i]);
            } else if (p3_sort(text,(uint32_t)m,col,&p,w,scratch-m)) return -1;
            rc=limit<extra || encode_parts(crew,workers,col,m,payload+extra,limit-extra,&z,w,scratch-m,c,log);
            if (!rc) z+=extra;
        }
        if (rc) z=n;
    }
    if (z==n) {
        if (cap-P3_HEADER<n) return -1;
        f=0; c=4; log=0; m=n; p=0; extra=0;
        if (n) memcpy(payload,src,n);
    }
    memcpy(dst,"N4",2); dst[2]=(uint8_t)(f+8*c+(extra?128:0)); dst[3]=(uint8_t)log;
    put32(dst+4,n); put32(dst+8,m); put32(dst+12,p);
    put32(dst+16,z); put32(dst+20,p4_check(dst,z,src,n));
    *written=z+P3_HEADER;
    return 0;
}

int p3_pack(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written,
            void *work,size_t bytes,unsigned f,unsigned c,unsigned log) {
    return pack(DEFAULT_POLICY,src,n,dst,cap,written,work,bytes,f,c,log,0,NULL,1);
}
int p4_pack_crew(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written,
                 void *work,size_t bytes,unsigned c,unsigned log,kolmo_crew *crew,int workers) {
    return pack(DEFAULT_POLICY,src,n,dst,cap,written,work,bytes,4,c,log,1,crew,workers);
}
int p3_pack_sampled(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written,
                    void *work,size_t bytes,unsigned c,unsigned log) {
    return pack(DEFAULT_POLICY,src,n,dst,cap,written,work,bytes,4,c,log,1,NULL,1);
}
size_t p3_sampled_dec_bytes(size_t n) {
    if (!n || n>P3_LIMIT) return p3_auto_dec_bytes(n);
    return p3_auto_dec_bytes(n)+17u*1024;
}
int p3_unpack_crew(const uint8_t *src,size_t len,uint8_t *dst,size_t n,void *work,size_t bytes,
                   kolmo_crew *crew,int workers) {
    if (n>P3_LIMIT || !src || len<P3_HEADER || (n&&!dst) ||
        memcmp(src,"N4",2) || get32(src+4)!=n) return -1;
    unsigned f=src[2]&7,c=(src[2]>>3)&15,log=src[3],sample=src[2]>>7;
    size_t m=get32(src+8),z=len-P3_HEADER;
    uint32_t primary=get32(src+12);
    if (z!=get32(src+16) || z>n || (c>6 && c!=8) || c==5 || f>3 ||
        !log_ok(log) || (log && (c>2 || m<=((size_t)1<<log))) ||
        (c==6 && f!=2) || (c>=3?primary!=0:(!primary || primary>m)) ||
        m>bound(n) || (!f && m!=n) || (f!=2 && m>n) ||
        (f==2 && m<=n) || (c==4 && z!=m) ||
        (z==n && (c!=4 || f))) return -1;
    int subset=!f || (f==1 && m<=shorter(n)) || (f==2 && c==6);
    size_t need=subset?p3_auto_dec_bytes(n):p3_dec_bytes(n);
    if (workers<1) return -1;
    if (sample) {
        if (!subset || c>2 || m<=p3_row_step((uint32_t)m)) return -1;
        need=p3_sampled_dec_bytes(n);
    }
    if (!valid(work,bytes,need)) return -1;
    if (!n) return get32(src+20)==p4_check(src,0,NULL,0)?0:-1;
    if (!m || !z) return -1;
    const uint8_t *payload=src+P3_HEADER;
    uint8_t *w=work,*text=f?w+need-m:dst;
    size_t scratch=f?need-m:need;
    if (c==6) {
        size_t used;
        if (planes(1,payload,z,text,m,n,&used) || used!=m) return -1;
    } else if (c==4) memcpy(text,payload,m);
    else if (c==8) {
        if (p4_ans_decode(payload,z,text,m)) return -1;
    } else if (c==3) {
        if (krans_decode(payload,z,text,m)) return -1;
    } else if (sample) {
        uint32_t rows[64],step=p3_row_step((uint32_t)m);
        size_t count=p3_row_count((uint32_t)m,step);
        if (count<2 || count>64 || 4*(count-1)>=z) return -1;
        size_t extra=4*(count-1);
        rows[0]=primary;
        for (size_t i=1;i<count;i++) rows[i]=get32(payload+4*(i-1));
        if (decode_parts(crew,workers,payload+extra,z-extra,text,m,w,scratch,c,log) ||
            p4_chain_inverse(crew,workers,text,(uint32_t)m,step,rows,count,text,w,scratch)) return -1;
    } else if (decode_parts(crew,workers,payload,z,text,m,w,scratch,c,log) ||
               n59_invert(text,m,primary,w,scratch)) return -1;
    if ((f==1 && p3_expand(text,m,dst,n)) ||
        (f==2 && p3_weave(text,m,dst,n)) ||
        (f==3 && klzp_decode_work(text,m,dst,n,w,scratch))) return -1;
    return get32(src+20)==p4_check(src,z,dst,n)?0:-1;
}

int p3_unpack(const uint8_t *src,size_t len,uint8_t *dst,size_t n,void *work,size_t bytes) {
    return p3_unpack_crew(src,len,dst,n,work,bytes,NULL,1);
}

/* Size-only research arm. One extra temporary frame, no decoder change.
 * A partial second attempt never replaces a complete first frame. */
size_t p4_compare_bytes(size_t n) {
    if(n>P3_LIMIT) return SIZE_MAX;
    return p3_auto_enc_bytes(n)+n+P3_HEADER;
}

int p4_compare(const uint8_t *src,size_t n,uint8_t *dst,size_t cap,size_t *written,
               void *work,size_t bytes) {
    if(!written) return -1;
    *written=0;
    if(!dst || (n && !src) || cap<P3_HEADER || !valid(work,bytes,p4_compare_bytes(n))) return -1;
    size_t a=p3_auto_enc_bytes(n),first=0,second=0;
    uint8_t *tmp=(uint8_t *)work+a;
    if(pack(GUARDED,src,n,tmp,n+P3_HEADER,&first,work,a,4,7,0,0,NULL,1)) return -1;
    /* The first frame is complete. A tight caller buffer can still fit the second. */
    int rc=pack(SPARSE,src,n,dst,cap,&second,work,a,4,7,0,0,NULL,1);
    if(!rc && second<first) {
        *written=second;
        return 0;
    }
    if(first>cap || (rc && cap>=n+P3_HEADER)) return -1;
    memcpy(dst,tmp,first);
    *written=first;
    return 0;
}
