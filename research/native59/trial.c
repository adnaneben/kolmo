/* SPDX-License-Identifier: Apache-2.0
 * Size oracle. This deliberately evaluates alternatives exhaustively.
 * The 128 MiB cap keeps all size arithmetic below SIZE_MAX even on ILP32. */
#include "trial.h"
#include "rank.h"
#include "compact.h"
#include "ksa/ksa.h"
#include "kbwt/kbwt.h"
#include "klzp/klzp.h"
#include "kqlfc/kqlfc.h"
#include "krange/krange.h"
#include <string.h>

static size_t max2(size_t a, size_t b) { return a>b?a:b; }
static size_t align8(size_t n) { return (n+7u)&~(size_t)7; }
static size_t lzp_max(size_t n) { return n*7/8; }

static size_t sort_space(size_t n, size_t m) {
    /* SA first, then the cursor slab which becomes the BWT column.
     * Once the SA is dead, place rank packets and entropy trial in
     * its slot or beyond the column (see trial layout below). */
    size_t col = align8(4*m);
    return max2(col+max2(ksa_induced_bytes((uint32_t)m),m),2*m+m/2+n);
}
size_t n59_enc_bytes(size_t n) {
    if (n>N59_MAX) return SIZE_MAX;
    if (!n) return 0;
    size_t m = lzp_max(n);
    return max2(sort_space(n,n),m+max2(sort_space(n,m),klzp_bytes(n)));
}
size_t n59_dec_bytes(size_t n) {
    if (n>N59_MAX) return SIZE_MAX;
    /* The LF table is at offset zero. Its first 1.5m bytes hold
     * entropy output until inverse rank mapping is complete. */
    size_t m=lzp_max(n);
    return max2(4*n, max2(5*m,klzp_bytes(n)+m));
}
static void put32(uint8_t *p, uint32_t v) {
    for (unsigned i=0;i<4;i++) p[i]=(uint8_t)(v>>(8*i));
}
static uint32_t get32(const uint8_t *p) {
    uint32_t v=0;
    for (unsigned i=0;i<4;i++) v|=(uint32_t)p[i]<<(8*i);
    return v;
}
static uint32_t check(const uint8_t *p,size_t n) {
    uint32_t h=2166136261u;
    for (size_t i=0;i<n;i++) h=(h^p[i])*16777619u;
    return h;
}
static int valid(void *p, size_t bytes, size_t need) {
    return need!=SIZE_MAX && bytes>=need && (!need || (p && !((uintptr_t)p&7)));
}

int n59_pack(const uint8_t *in,size_t n,uint8_t *out,size_t cap,size_t *written,
             void *work,size_t bytes,unsigned mask) {
    if (!written) return -1;
    *written=0;
    size_t need=n59_enc_bytes(n);
    if (!out || (n && !in) || cap<N59_HEADER || !valid(work,bytes,need) || mask>N59_ALL) return -1;
    uint8_t *w=work;
    size_t best=n, avail=cap-N59_HEADER;
    unsigned winner=8;
    uint32_t bm=(uint32_t)n,bk=bm,bp=0;
    for (unsigned l=0;l<2 && n && best;l++) {
        if (!(mask & (0x155u<<l))) continue;
        size_t m=n;
        const uint8_t *text=in;
        if (l) {
            size_t bound=lzp_max(n);
            uint8_t *pre=w+need-bound;
            if (klzp_encode_work(in,n,pre,bound,&m,w,need-bound)) continue;
            text=pre;
        }
        /* The suffix array dies at the end of the gather. */
        uint32_t *sa=work, primary;
        size_t offset=align8(m*4);
        uint8_t *col=w+offset;
        if (ksa_induced(text,(uint32_t)m,sa,col,ksa_induced_bytes((uint32_t)m)) ||
            kbwt_forward(text,(uint32_t)m,sa,col,&primary)) return -1;
        /* Reuse the array for packets and candidate bytes. A very short
         * predicted block can leave less space there than the trial
         * requires. Only then relocate the column. */
        uint8_t *scratch=w;
        if (offset < m+m/2+n) {
            memmove(w,col,m);
            col=w;
            scratch=w+m;
        }
        if (mask & (256u<<l)) {
            size_t z;
            if (!rank_pack(col,m,scratch,best-1,&z)) {
                best=z; winner=10+l; bm=bk=(uint32_t)m; bp=primary;
                if (z<=avail) memcpy(out+N59_HEADER,scratch,z);
            }
        }
        for (unsigned q=0;q<=2;q+=2) {
            if (!(mask & (0x11u<<(q+l)))) continue;
            size_t k=m;
            const uint8_t *model=col;
            if (q) {
                if (kqlfc_encode(col,m,scratch,m+m/2,&k)) return -1;
                model=scratch;
            }
            uint8_t *trial=scratch+(q?k:0);
            for (unsigned a=0;a<=4;a+=4) {
                unsigned mode=l+q+a;
                if (!(mask & (1u<<mode)) || !best) continue;
                size_t z=0, lim=best-1;
                if ((a?krans_encode:krange_encode)(model,k,trial,lim,&z)) continue;
                best=z; winner=mode; bm=(uint32_t)m; bk=(uint32_t)k; bp=primary;
                if (z<=avail) memcpy(out+N59_HEADER,trial,z);
            }
        }
    }
    if (best>avail) return -1;
    if (winner==8 && n) memcpy(out+N59_HEADER,in,n);
    memcpy(out,"N5\1",3); out[3]=(uint8_t)winner;
    put32(out+4,(uint32_t)n); put32(out+8,bm); put32(out+12,bk);
    put32(out+16,bp); put32(out+20,check(in,n));
    *written=N59_HEADER+best;
    return 0;
}

int n59_unpack(const uint8_t *in,size_t len,uint8_t *out,size_t n,void *work,size_t bytes) {
    size_t need=n59_dec_bytes(n);
    if (!in || len<N59_HEADER || (n && !out) || !valid(work,bytes,need) ||
        memcmp(in,"N5\1",3) || get32(in+4)!=n) return -1;
    unsigned flags=in[3];
    size_t m=get32(in+8),k=get32(in+12),z=len-N59_HEADER;
    uint32_t p=get32(in+16);
    const uint8_t *payload=in+N59_HEADER;
    if (flags==8) {
        if (m!=n || k!=n || p || z!=n) return -1;
        if (n) memcpy(out,payload,n);
    } else {
        int fused=flags==10 || flags==11;
        if ((!fused && flags>7) || !m || !k || !p || p>m || !z || z>=n ||
            ((flags&1)? m>lzp_max(n) : m!=n) ||
            ((!fused && (flags&2))? k>m+m/2 : k!=m)) return -1;
        uint8_t *w=work,*col=out;
        uint8_t *pre=(flags&1)? w+need-m:out;
        if (fused) {
            if (rank_unpack(payload,z,col,m)) return -1;
        } else if (((flags&4)?krans_decode:krange_decode)(payload,z,(flags&2)?w:col,k)) return -1;
        if (!fused && (flags&2) && kqlfc_decode(w,k,col,m)) return -1;
        if (flags&1) {
            if (kbwt_inverse_work(col,(uint32_t)m,p,pre,w,4*m)) return -1;
        } else if (n59_invert(col,m,p,w,4*m)) return -1;
        if ((flags&1) && klzp_decode_work(pre,m,out,n,w,need-m)) return -1;
    }
    return get32(in+20)==check(out,n)?0:-1;
}
