/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. A permanent test that reaches lane DW's one-thread walk in
 * LINK MODE 1 (plain links() entries above 2^24 rows, unfused) with PJM frames (policies 8-12), and policy 7 beside them
 * (lanes/R7-verify-frames.md nit 2: until now only policy-7 frames reached mode 1; under policies 8-12 the same columns
 * took mode 4, the fused links).
 *
 * WHICH PJM FRAMES TAKE MODE 1. mask_walk() picks mode 1 for a column of more than MOD = 2^24 rows inverted from
 * links() (b4_inverse(), not b4_inverse_links()), not wide and not compact (n <= INV_COMPACT_MIN = 32 MiB). A PJM block
 * decoded at one thread takes the fused path (mode 4 above 2^24 rows) when j_fusable() accepts it:
 *   - b4_unpack() (decode_chain(), held = 0): pjm_state_bytes() + sizeof(PjmLinks) <= m + b4_inverse_heap(m, 1), true
 *     for every m above 2^24, so these blocks are always fused there;
 *   - b4_unpack_ex() with a release (j_links_pass(), held = z, the frame's length: the command line's decoder, kwrap_
 *     p4j.h): fused only when the frame is small enough, pjm_state_bytes() + sizeof(PjmLinks) + z <= m + b4_inverse_
 *     heap(m, 1), i.e. z at most about m - 1.9 MB. A block that the model codes to more than that keeps the two-pass
 *     path: its column is written by pjm_dec_t(), links() builds plain entries, and the walk runs mode 1.
 * So a frame can: a single column block of 16-32 MiB whose PJM column is larger than about 91% of the block, decoded
 * by b4_unpack_ex() with a release at one thread (at 20 MiB: z above about 90.7% of the input). The input below is
 * 20 MiB of uniform random bytes with 16 fixed 8-byte tokens inserted at random (about 7.7% of the bytes): order 0 sees
 * nearly 8 bits per byte, the block sort codes most of each token for little, so the trial keeps the block sort
 * (COLUMN) and the frame stays above that share (the run prints it).
 * At test scale (P4J_TEST_SCALE) no frame can: blocks are at most J_BIG = 256 KiB there and MOD (2^24) is not scaled,
 * so every test-scale column has at most 2^18 rows (mode 0, or 2-4); hence this normal-scale test.
 *
 * What it checks, for each policy 7-12 (the frame is encoded once at four threads; the bytes do not depend on it):
 *   1. b4_unpack_ex(threads 1, release) is exact and its walk ran mode 1 and accepted (counted through inverse.c's
 *      INV_WALK hook, which runs the unchanged run_walk() afterwards when mask_walk() refuses); b4_unpack(threads 1)
 *      is exact (policies 8-12: through mode 4, the fused links, counted too) and b4_unpack(threads 4) is exact;
 *   2. damaged sampled rows (each of: one bit flipped in range, +1, -1, a random row, the primary row's value, a swap
 *      with the next row; the frame's CRC recomputed as damage_rows.c does), decoded by b4_unpack_ex(threads 1,
 *      release): every frame refused, and mode 1's walk refused at least once (its own verdict, not the CRC's).
 * Exit 0 when every policy passes. build.sh target "walk1" (about 2.5 minutes on this Mac). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int w1_walk(void *jv,int threads);
#define INV_WALK w1_walk
#include "sort.c"
#include "inverse.c"
static unsigned long w1_seen[5],w1_ok[5];
static int w1_walk(void *jv,int threads) {
    Jobs *j=jv;
    if(threads==1 && j->n>=MW_MIN && j->count>=2 && j->count<=RULE_ROWS) {
        int mode=j->pk?3:j->wide?2:j->lf?4:j->n>MOD?1:0; /* mask_walk()'s choice */
        w1_seen[mode]++;
        if(mask_walk(j)) { w1_ok[mode]++; return 0; }
    }
    return run_walk(j,threads);
}
#include "frame.c"
#include "model/pjm.c"

static uint64_t st=UINT64_C(0x5EED20261225);
static uint64_t rnd(void) { /* splitmix64 */
    uint64_t z=(st+=UINT64_C(0x9E3779B97F4A7C15));
    z=(z^(z>>30))*UINT64_C(0xBF58476D1CE4E5B9);
    z=(z^(z>>27))*UINT64_C(0x94D049BB133111EB);
    return z^(z>>31);
}
static uint32_t rd32(const uint8_t *p) { return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static void wr32(uint8_t *p,uint32_t v) { for(int k=0;k<4;k++) p[k]=(uint8_t)(v>>(8*k)); }
typedef struct { uint8_t *p; int calls; } Rel;
static void rel_cb(void *ctx) { Rel *r=ctx; r->calls++; free(r->p); r->p=NULL; }
/* the command line's decode: a private copy of the frame, released by the decoder */
static int dec_rel(const uint8_t *f,size_t z,uint8_t *out,size_t n) {
    Rel r={malloc(z),0};
    if(!r.p) return -2;
    memcpy(r.p,f,z);
    int rc=b4_unpack_ex(r.p,z,out,n,1,SIZE_MAX,rel_cb,&r);
    if(r.calls>1) return -3;
    free(r.p); /* NULL when released */
    return rc;
}
static void snap(unsigned long s[5],unsigned long o[5]) { memcpy(s,w1_seen,sizeof w1_seen); memcpy(o,w1_ok,sizeof w1_ok); }
#ifndef W1_N
#define W1_N (20u<<20)
#endif
int main(void) {
    const size_t n=W1_N;
    uint8_t *x=malloc(n),*back=malloc(n);
    size_t cap=b4_bound(n);
    uint8_t *f=malloc(cap),*g=malloc(cap);
    if(!x || !back || !f || !g) return 2;
    /* uniform random bytes, and about one position in 96 starts one of 16 fixed tokens of 8 bytes (about 7.7% of the
     * bytes): order 0 sees nearly 8 bits per byte, the block sort codes a token's last 7 bytes almost for free */
    uint8_t tok[16][8];
    for(int t=0;t<16;t++) for(int k=0;k<8;k++) tok[t][k]=(uint8_t)rnd();
    for(size_t i=0;i<n;) {
        if(rnd()%96==0) { const uint8_t *t=tok[rnd()%16]; for(int k=0;k<8 && i<n;k++) x[i++]=t[k]; }
        else x[i++]=(uint8_t)rnd();
    }
    int bad=0;
    for(int policy=B4_P4J;policy<=B4_PJM_AUTO;policy++) {
        unsigned long s0[5],o0[5],s1[5],o1[5];
        size_t z=b4_pack(x,n,f,cap,policy,4);
        if(!z) { printf("walk1 policy=%d: pack failed FAIL\n",policy); bad=1; continue; }
        uint32_t block=rd32(f+8);
        unsigned count=block?(unsigned)((n+block-1)/block):0,method=f[16+4],R=f[16+6];
        /* 1. exact decodes; mode 1 accepted on the released path */
        snap(s0,o0);
        int rc=dec_rel(f,z,back,n),ok=!rc && !memcmp(back,x,n);
        snap(s1,o1);
        unsigned long m1=o1[1]-o0[1];
        snap(s0,o0);
        int rc1=b4_unpack(f,z,back,n,1),ok1=!rc1 && !memcmp(back,x,n);
        snap(s1,o1);
        unsigned long m4=o1[4]-o0[4];
        int rc4=b4_unpack(f,z,back,n,4),ok4=!rc4 && !memcmp(back,x,n);
        /* 2. damaged rows of the first block, the released one-thread decode */
        unsigned long tried=0,refused=0,m1ref=0;
        snap(s0,o0);
        if(count==1) {
            size_t at0=16+8;
            uint32_t m=method==6?rd32(f+16+8+4*(size_t)R):(uint32_t)n; /* COPIED_COLUMN: the payload's first 4 bytes */
            for(unsigned k=0;k<R && k<4;k++) {
                size_t at=at0+4*(size_t)k;
                uint32_t v=rd32(f+at),alt[6];
                alt[0]=v^(1u<<(rnd()%20)); alt[1]=v+1; alt[2]=v-1; alt[3]=(uint32_t)(1+rnd()%m); alt[4]=rd32(f+at0);
                alt[5]=k+1<R?rd32(f+at+4):v;
                for(int q=0;q<6;q++) {
                    if(alt[q]==v || !alt[q] || alt[q]>m) continue;
                    memcpy(g,f,z); wr32(g+at,alt[q]);
                    if(q==5) wr32(g+at+4,v); /* the swap */
                    uint32_t c=kolmo_crc32c(kolmo_crc32c(kolmo_crc32c(0,g,12),g+16,z-16),x,n);
                    wr32(g+12,c);
                    tried++;
                    if(dec_rel(g,z,back,n)) refused++;
                }
            }
        }
        snap(s1,o1);
        m1ref=(s1[1]-s0[1])-(o1[1]-o0[1]);
        int pass=ok && ok1 && ok4 && m1>0 && (policy==B4_P4J || m4>0) && count==1 && tried>0 && refused==tried && m1ref>0;
        printf("walk1 policy=%d n=%zu z=%zu (%.1f%%) blocks=%u method=%u rows=%u: released 1T %s (mode-1 walks accepted %lu), "
               "1T %s (mode-4 walks accepted %lu), 4T %s; damaged rows %lu, refused %lu (mode-1 walks refusing %lu) %s\n",
               policy,n,z,100.0*(double)z/(double)n,count,method,R,ok?"exact":"WRONG",m1,ok1?"exact":"WRONG",m4,
               ok4?"exact":"WRONG",tried,refused,m1ref,pass?"ok":"FAIL");
        if(!pass) bad=1;
    }
    printf("walk1: %s\n",bad?"FAIL":"policies 7-12 reach the one-thread walk's mode 1 (released decode) and decode exactly; damaged rows refused");
    free(x); free(back); free(f); free(g);
    return bad;
}
