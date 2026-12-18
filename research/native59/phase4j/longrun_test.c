/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17 (lane F): new file, not Codex code. Regression test for lanes/E-verify.md finding 1: lane C's
 * run coder could not code a run of 2^23 bytes or more, and the encoder wrote frames that no decoder accepts.
 * runs.h now has a long-run escape (runs.h "THE LONG-RUN ESCAPE", FORMAT.md "Long runs"), used by P4J frames
 * of versions 3 and 4. Built by build.sh target `longrun` with -DP4J_SELFCHECK (every b4_pack() decodes its own
 * frame and aborts on a mismatch) and -DP4J_TEST_HOOKS (p4j_test_force: the mode of every block is forced
 * instead of chosen by the trial), natively and under ASan+UBSan.
 *
 *   longrun_test unit                  part U only (the run coder alone, around the limit)
 *   longrun_test frames [FILE...]      part U, then part F (frames), then each FILE through policies 7-12
 *   longrun_test files FILE...         only the FILEs (e.g. the verifier's dr-b and motif-40M)
 * Environment: LR_LENGTHS="a b c" replaces the run lengths of part F; LR_POLICIES="7 8 ..." the policies.
 *
 * Part U, the run coder alone (runs.h):
 *  U1  the escape's number coder rf_put_wide()/rf_get_wide() on 1, 2, ..., 2^31, 2^32-1 and 4000 random values
 *      of every bit length, one stream, exact end;
 *  U2  run lengths 1, 16, 17, 2^23-3 .. 2^23+2, 2^24-1, 2^24, 2^24+5, 2^25-1, 2^25, 2^25+1 in five layouts (the
 *      run alone, then one other byte, after one other byte, two long runs of different bytes, a long run that
 *      comes back after short runs): escape mode round-trips with as many escapes as runs >= 2^23-1; one byte
 *      less capacity is refused; length n-1 and n+1 and a cut stream are refused; plain mode gives the same
 *      bytes whenever every run is shorter than 2^23-1, round-trips a run of exactly 2^23-1, and refuses (0) a
 *      longer one instead of writing an undecodable stream; a plain stream with a run of exactly 2^23-1 is not
 *      read as itself in escape mode (which is why the frame version marks the mode);
 *  U3  hand-built streams from FORMAT.md's description of the escape (one run, E given): equal to the encoder's
 *      bytes; E one too large for n, E = 2^31 and E = 2^32-1 are refused without reading or writing out of
 *      bounds (ASan build).
 * Part F, frames (b4_pack / b4_unpack, policies 7-12, threads 1 and 4):
 *  inputs per run length L in 2^23-1, 2^23, 2^23+1, 2^24+5, 2^25 (32 MiB):
 *   - "byte": L bytes of 'a'; the trial's own choice, and forced RAW, DIRECT_RUN, COLUMN (no prefilter),
 *     DIFFERENCE lag 1 and lag 32, STATIC, DELTA, MEAN, COLUMN with the prefilter (COPIED);
 *   - "pairs": "0 r" pairs (or "0 0 0 r" groups) with random r, whose BWT column holds one run of exactly L
 *     zeros (make_pairs(); for 2^25 a 32 MiB input with a run of 24 MiB); the trial's choice (COLUMN);
 *   - "copy": make_copyrun(), a block that the copy prefilter reduces to a string with a long column run; the
 *     trial's choice and the forced COLUMN with the prefilter (COPIED_COLUMN: the reduced
 *     column holds the long run);
 *  checks: the frame is the same at 1 and 4 threads, decodes exactly at 1 and 4 threads (and passes the
 *  self-check); the forced mode is the block's mode; parsing the frame as FORMAT.md says, the version is 3 or 4
 *  exactly when a run-coded stream (decoded independently here) holds a run of 2^23-1 bytes or more; the frame
 *  relabelled to the other version (CRC recomputed) and cut frames are refused.
 * Prints one line per frame case and a coverage table; exit 0 = all passed. */
#include "runs.h"
#include "frame.h"
#include "model/pjm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t kolmo_crc32c(uint32_t crc,const void *buf,size_t len); /* frame.c (src/arch/crc32c.c) */
static unsigned long checks,failures;
static void check(int ok,const char *what,unsigned long a,unsigned long b) {
    checks++;
    if(!ok) { failures++; printf("FAIL: %s (%lu, %lu)\n",what,a,b); fflush(stdout); }
}
static uint64_t state=UINT64_C(0x1F2017);
static uint64_t rnd(void) { /* splitmix64 */
    uint64_t z=(state+=UINT64_C(0x9E3779B97F4A7C15));
    z=(z^(z>>30))*UINT64_C(0xBF58476D1CE4E5B9);
    z=(z^(z>>27))*UINT64_C(0x94D049BB133111EB);
    return z^(z>>31);
}
static void *xmalloc(size_t n) {
    void *p=malloc(n?n:1);
    if(!p) { printf("out of memory (%zu)\n",n); exit(2); }
    return p;
}
static uint32_t rd32(const uint8_t *p) { return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static void wr32(uint8_t *p,uint32_t v) { for(int i=0;i<4;i++) p[i]=(uint8_t)(v>>(8*i)); }
/* longest run and the number of runs of at least RF_RUN_MAX bytes */
static void runs_of(const uint8_t *x,size_t n,size_t *longest,unsigned *big) {
    *longest=0; *big=0;
    for(size_t i=0;i<n;) {
        size_t j=i+1;
        while(j<n && x[j]==x[i]) j++;
        if(j-i>*longest) *longest=j-i;
        if(j-i>=RF_RUN_MAX) (*big)++;
        i=j;
    }
}

/* ---------------------------------------------------------------- U1 */
static void unit_wide(void) {
    enum { COUNT=4000+19 };
    static uint32_t v[COUNT];
    static const uint32_t fixed[19]={1,2,3,4,5,7,8,255,256,(1u<<23)-1,1u<<23,(1u<<23)+1,(1u<<24)+5,1u<<25,
                                     (1u<<31)-1,1u<<31,(1u<<31)+1,UINT32_MAX-1,UINT32_MAX};
    for(int i=0;i<COUNT;i++) {
        if(i<19) v[i]=fixed[i];
        else { unsigned bits=1+(unsigned)(rnd()%32); v[i]=(uint32_t)(rnd()>>(64-bits))|(1u<<(bits-1)); }
    }
    size_t cap=COUNT*16+16;
    uint8_t *buf=xmalloc(cap);
    RfEnc a={.hi=UINT32_MAX,.at=0,.limit=(unsigned)cap,.dst=buf};
    RfWide w;
    rf_wide_init(&w);
    for(int i=0;i<COUNT;i++) rf_put_wide(&a,&w,v[i]);
    for(int i=3;i>=0;i--) buf[a.at++]=(uint8_t)(a.lo>>(8*i));
    check(!a.failed,"U1 wide number stream fits",a.at,0);
    uint8_t *s=xmalloc(a.at);
    memcpy(s,buf,a.at);
    RfDec d={.hi=UINT32_MAX,.at=0,.limit=a.at,.src=s};
    for(int i=0;i<4;i++) d.code=(d.code<<8)|s[d.at++];
    RfWide w2;
    rf_wide_init(&w2);
    unsigned bad=0;
    for(int i=0;i<COUNT;i++) if(rf_get_wide(&d,&w2)!=v[i]) bad++;
    check(!bad && !d.failed && d.at==d.limit && d.code==d.lo,"U1 wide numbers round-trip and end exactly",bad,d.at);
    printf("U1 wide number coder: %d values (1 .. 2^32-1) in %u bytes, %s\n",COUNT,a.at,bad?"WRONG":"exact");
    free(buf); free(s);
}

/* ---------------------------------------------------------------- U2 */
static unsigned long u2_streams,u2_escapes,u2_plus1,u2_same;
static void unit_stream(const uint8_t *x,unsigned n,const char *what) {
    size_t longest; unsigned big;
    runs_of(x,n,&longest,&big);
    unsigned cap=n+n/2+64;
    uint8_t *e=xmalloc(cap),*p=xmalloc(cap),*out=xmalloc((size_t)n+2);
    unsigned esc=~0u,esc2=~0u;
    int zp=-1;
    int z=runs_j_encode(x,n,e,cap,&esc);
    check(z>0,"U2 escape-mode encode",n,0);
    if(z<=0) goto done;
    check(esc==big,"U2 escapes = runs of at least 2^23-1",esc,big);
    u2_streams++; u2_escapes+=esc;
    uint8_t *s=xmalloc((size_t)z); /* exact size: ASan catches a read past the stream */
    memcpy(s,e,(size_t)z);
    out[n]=0x5a;
    int r=runs_j_decode(out,n,s,(unsigned)z,&esc2);
    check(r==(int)n && !memcmp(out,x,n) && esc2==big && out[n]==0x5a,"U2 escape-mode decode",n,esc2);
    check(runs_j_encode(x,n,p,(unsigned)z,NULL)==z && !memcmp(p,e,(size_t)z),"U2 exact capacity",n,(unsigned)z);
    check(runs_j_encode(x,n,p,(unsigned)z-1,NULL)==0,"U2 one byte less capacity refused",n,(unsigned)z);
    /* n-1: refused whenever the stream has an escape; without one, plain mode's verdict (Codex's coder can accept
     * n-1 on a tiny stream, e.g. "ab" read as "a"; the frame refuses a wrong length) */
    if(n>1) {
        int vj=runs_j_decode(out,n-1,s,(unsigned)z,NULL);
        if(big) check(vj==0,"U2 length n-1 refused",n,0);
        else check(vj==runs_fast_decode(out,n-1,s,(unsigned)z),"U2 length n-1: same verdict as plain mode",n,0);
    }
    /* n+1: the run coder alone does not store n, and Codex's coder (plain mode) can accept n+1 on a stream that
     * ends early (one more short run decoded from the flush bytes); the frame refuses it by its length rules and
     * CRC. Required here: escape mode gives plain mode's verdict whenever the stream has no escape. */
    {
        int vj=runs_j_decode(out,n+1,s,(unsigned)z,NULL);
        if(!big) check(vj==runs_fast_decode(out,n+1,s,(unsigned)z),"U2 length n+1: same verdict as plain mode",n,0);
        u2_plus1+=vj!=0;
    }
    check(runs_j_decode(out,n,s,(unsigned)z-1,NULL)==0,"U2 cut stream refused",n,0);
    /* plain mode (P4B1, P4J versions 1 and 2) */
    zp=runs_fast(x,NULL,n,p,NULL,cap);
    if(longest<RF_RUN_MAX) {
        check(zp==z && !memcmp(p,e,(size_t)z),"U2 plain = escape bytes below 2^23-1",n,(unsigned)zp);
        /* CLAUDE 2026-12-17 (lane I): the P4J plain mode (versions 1 and 2, runs_j_plain_decode()) reads such a
         * stream exactly as the old plain decoder */
        check(runs_j_plain_decode(out,n,p,(unsigned)zp)==(int)n && !memcmp(out,x,n),"U2 P4J plain mode below 2^23-1",n,0);
    } else if(longest==RF_RUN_MAX) {
        check(zp>0,"U2 plain encodes a run of exactly 2^23-1",n,0);
        if(zp>0) {
            check(runs_fast(NULL,out,n,NULL,p,(unsigned)zp)==(int)n && !memcmp(out,x,n),"U2 plain decode at 2^23-1",n,0);
            /* E = 1 is one 0 decision, which leaves the coder's low end where it was: when the run of exactly 2^23-1
             * bytes is the stream's last run, the two streams are the same bytes and both modes read them alike
             * (FORMAT.md, "Long runs"). Otherwise they differ, and escape mode does not read the plain stream as
             * itself. */
            int same=zp==z && !memcmp(p,e,(size_t)z);
            int alien=runs_j_decode(out,n,p,(unsigned)zp,NULL)==(int)n && !memcmp(out,x,n);
            check(same?alien:!alien,"U2 a plain stream with a run of 2^23-1 read in escape mode",n,(unsigned long)same);
            u2_same+=same;
            /* CLAUDE 2026-12-17 (lane I): the P4J plain mode (versions 1 and 2) refuses a run of exactly 2^23-1, so
             * neither the plain stream nor (when the bytes are the same) the escape stream decodes there: the
             * relabelled frame of lanes/F-verify.md finding 1 is refused */
            check(runs_j_plain_decode(out,n,p,(unsigned)zp)==0,"U2 P4J plain mode refuses a run of exactly 2^23-1",n,0);
            if(same) check(runs_j_plain_decode(out,n,e,(unsigned)z)==0,"U2 P4J plain mode refuses the E = 1 escape stream",n,0);
        }
    } else {
        check(zp==0,"U2 plain refuses a run longer than 2^23-1",n,(unsigned)zp);
    }
    free(s);
done:
    printf("U2 %-34s n=%-9u longest=%-9zu escapes=%u stream=%d plain=%d\n",what,n,longest,esc,z,zp);
    free(e); free(p); free(out);
}
static void unit_runs(void) {
    static const unsigned L[]={1,16,17,RF_RUN_MAX-2,RF_RUN_MAX-1,RF_RUN_MAX,RF_RUN_MAX+1,RF_RUN_MAX+2,RF_RUN_MAX+3,
                               (1u<<24)-1,1u<<24,(1u<<24)+5,(1u<<25)-1,1u<<25,(1u<<25)+1};
    uint8_t *x=xmalloc(((size_t)1<<25)*2+64);
    char what[64];
    for(unsigned k=0;k<sizeof L/sizeof *L;k++) {
        unsigned l=L[k];
        memset(x,'a',l);
        snprintf(what,sizeof what,"a^%u",l); unit_stream(x,l,what);
        x[l]='b';
        snprintf(what,sizeof what,"a^%u b",l); unit_stream(x,l+1,what);
        x[0]='b'; memset(x+1,'a',l);
        snprintf(what,sizeof what,"b a^%u",l); unit_stream(x,l+1,what);
        if(l<=(1u<<24)+5) {
            memset(x,'a',l); memset(x+l,0,l);
            snprintf(what,sizeof what,"a^%u 0^%u",l,l); unit_stream(x,2*l,what);
            unsigned n=0;
            memset(x,'a',l); n=l;
            for(int i=0;i<40;i++) x[n++]=(uint8_t)("xyz"[i%3]);
            memset(x+n,'a',l); n+=l;
            x[n++]='q';
            snprintf(what,sizeof what,"a^%u xyz.. a^%u q",l,l); unit_stream(x,n,what);
        }
    }
    free(x);
    printf("U2 run coder: %lu streams, %lu escapes; length n+1 accepted by the run decoder alone on %lu streams (as Codex's coder; the frame refuses it); %lu streams with a final run of exactly 2^23-1 identical in both modes\n",u2_streams,u2_escapes,u2_plus1,u2_same);
}

/* ---------------------------------------------------------------- U3 */
/* FORMAT.md, "Long runs", for a block that is one run of byte c and length L >= 2^23-1: byte 0 is c (the first
 * run head is stored, rank = c on the identity queue), then the length RF_RUN_MAX in the run model of context
 * category(c)*8 + 0, then E = L - RF_RUN_MAX + 1 in the fresh escape model, then the 4-byte flush. */
static unsigned craft(uint8_t *dst,unsigned cap,uint8_t c,uint32_t E) {
    RfModels m;
    rf_init(&m);
    RfEnc a={.hi=UINT32_MAX,.at=1,.limit=cap,.dst=dst};
    dst[0]=c;
    rf_put_number(&a,m.run+rf_category(c)*8,RF_RUN_MAX,22);
    RfWide w;
    rf_wide_init(&w);
    rf_put_wide(&a,&w,E);
    for(int i=3;i>=0;i--) dst[a.at++]=(uint8_t)(a.lo>>(8*i));
    return a.failed?0:a.at;
}
static void unit_crafted(void) {
    unsigned n=(1u<<24)+5,ok=0;
    uint8_t *x=xmalloc(n),*out=xmalloc((size_t)n+1),*e=xmalloc(n),buf[64];
    memset(x,0x37,n);
    unsigned E=n-RF_RUN_MAX+1,z=craft(buf,sizeof buf,0x37,E);
    int ze=runs_j_encode(x,n,e,n,NULL);
    check(z && ze==(int)z && !memcmp(buf,e,z),"U3 hand-built stream = encoder stream",z,(unsigned)ze);
    uint8_t *s=xmalloc(z);
    memcpy(s,buf,z);
    out[n]=0xa5;
    check(runs_j_decode(out,n,s,z,NULL)==(int)n && !memcmp(out,x,n) && out[n]==0xa5,"U3 hand-built stream decodes",n,0);
    static const uint32_t badE[]={0,1u<<31,UINT32_MAX};
    for(int k=0;k<3;k++) {
        uint32_t b=k?badE[k]:E+1;
        unsigned zb=craft(buf,sizeof buf,0x37,b);
        uint8_t *t=xmalloc(zb);
        memcpy(t,buf,zb);
        int r=runs_j_decode(out,n,t,zb,NULL);
        check(r==0 && out[n]==0xa5,"U3 a run longer than the block is refused",b,(unsigned)r);
        ok+=r==0;
        free(t);
    }
    printf("U3 hand-built escape streams: equal to the encoder's (%u bytes), %u of 3 overlong runs refused\n",z,ok);
    free(x); free(out); free(e); free(s);
}

/* ---------------------------------------------------------------- part F */
static const char *const mode_name[9]={"RAW","COLUMN","DIRECT_RUN","STATIC","DIFFERENCE","COPIED","COPIED_COLUMN",
                                       "DELTA","MEAN"};
/* coverage: [mode][policy-7]: cases whose coded string (run coder or PJM) held a run >= 2^23-1 */
static unsigned long cover_runs[9][6],cover_pjm[9][6],fcases,fescaped,fdamaged,frelabel_same;
/* Parse a P4J frame (FORMAT.md), decode each block's run-coded or PJM-coded string independently of
 * b4_unpack(), and return the number of run-coded runs of at least 2^23-1 bytes. *modes gets a bit per mode. */
static unsigned inspect(const uint8_t *f,size_t z,unsigned n,int policy,unsigned *modes,size_t *longest_out) {
    /* CLAUDE 2026-12-17 (lane I): the block size is read from the header (any equal split is valid, frame.c
     * j_valid_block(); the encoder now writes one block up to 64 MiB, two above). Was: count = ceil(n / 32 MiB). */
    unsigned version=f[3],block=rd32(f+8),count=block?(unsigned)(((size_t)n+block-1)/block):0;
    unsigned big_total=0;
    size_t p=16,pay=16;
    *modes=0; *longest_out=0;
    for(unsigned i=0;i<count;i++) pay+=8+4*(size_t)f[pay+6];
    for(unsigned i=0;i<count;i++) {
        unsigned len=rd32(f+p),mode=f[p+4],R=f[p+6],coder=f[p+7],raw=n-i*block<block?n-i*block:block;
        int column=mode==COLUMN || mode==DIFFERENCE || mode==COPIED_COLUMN;
        *modes|=1u<<mode;
        if(column || mode==DIRECT_RUN) {
            const uint8_t *st=f+pay+(mode==COPIED_COLUMN?4:0);
            unsigned m=mode==COPIED_COLUMN?rd32(f+pay):raw,sz=len-(mode==COPIED_COLUMN?4:0);
            uint8_t *col=xmalloc(m),*s=xmalloc(sz);
            memcpy(s,st,sz);
            int ok;
            if(coder) ok=!pjm_dec(s,sz,col,m);
            /* CLAUDE 2026-12-17 (lane R2): escape mode in versions 3 and 6 (was version > 2); PJM columns are now
             * lane G's stream version 2, decoded by the same pjm_dec() */
            else ok=(version==3 || version==6?runs_j_decode(col,m,s,sz,NULL):runs_fast_decode(col,m,s,sz))==(int)m;
            check(ok,"F block string decodes on its own",i,mode);
            size_t longest=0; unsigned big=0;
            if(ok) runs_of(col,m,&longest,&big);
            if(longest>*longest_out) *longest_out=longest;
            if(!coder) big_total+=big;
            if(longest>=RF_RUN_MAX && policy>=7) (coder?cover_pjm:cover_runs)[mode][policy-7]++;
            free(col); free(s);
        }
        p+=8+4*(size_t)R; pay+=len;
    }
    check(pay==z,"F table and payloads fill the frame",pay,z);
    return big_total;
}
static void frame_case(const char *kind,const uint8_t *x,unsigned n,int policy,int force,unsigned method,unsigned lag,
                       int prefilter) {
    p4j_test_force=(P4jTestForce){.on=force,.method=method,.lag=lag,.prefilter=prefilter};
    size_t cap=b4_bound(n);
    uint8_t *f1=xmalloc(cap),*f4=xmalloc(cap),*back=xmalloc((size_t)n+1);
    size_t z1=b4_pack(x,n,f1,cap,policy,1),z4=b4_pack(x,n,f4,cap,policy,4);
    p4j_test_force.on=0;
    check(z1>0,"F pack",n,(unsigned long)policy);
    if(!z1) goto done;
    check(z1==z4 && !memcmp(f1,f4,z1),"F frame equal at 1 and 4 threads",z1,z4);
    for(int t=1;t<=4;t*=4) {
        memset(back,0,n);
        check(!b4_unpack(f1,z1,back,n,t) && !memcmp(back,x,n),"F decode",n,(unsigned long)t);
    }
    unsigned modes; size_t longest;
    unsigned big=inspect(f1,z1,n,policy,&modes,&longest);
    /* CLAUDE 2026-12-17 (lane R2): the PJM policies write versions 5 (plain) and 6 (escape); was 2 and 4. The
     * check names keep "1/2" and "3/4" for the plain and escape versions of either layout. */
    /* CLAUDE 2026-12-18 (lane L): a frame of policies 8-12 without any column block (forced DIRECT_RUN, COPIED, ...)
     * is now written in the P4J1 layout, versions 1/3 (frame.c pack_j(), one representation per frame); was 5/6. */
    int layout2=policy!=B4_P4J && (modes&(1u<<COLUMN|1u<<DIFFERENCE|1u<<COPIED_COLUMN));
    unsigned version=f1[3],base=layout2?5:1,escv=layout2?6:3;
    check(version==(big?escv:base),"F version 3/4 exactly when a run-coded run >= 2^23-1",version,big);
    if(force && !prefilter) check(modes==1u<<method,"F forced mode is the block's mode",modes,method);
    fescaped+=big>0;
    /* relabel to the other mode's version, CRC recomputed. Version 1/2 -> 3/4: refused (no escape in the frame).
     * Version 3/4 -> 1/2: read in plain mode, so refused, except when every escape of the frame is a final run of
     * exactly 2^23-1 bytes (E = 1 leaves the stream's bytes as plain mode writes them; FORMAT.md "Long runs"):
     * then it decodes to the input. Never accepted with other bytes (b4_unpack() checks the CRC of the output). */
    /* CLAUDE 2026-12-17 (lane I): the exception is closed: the P4J plain mode refuses a run of exactly 2^23-1 bytes
     * (runs.h runs_j_plain_decode()), so a version 3/4 frame relabelled 1/2 is now always refused
     * (lanes/F-verify.md, finding 1). frelabel_same must stay 0. */
    {
        uint8_t *g=xmalloc(z1);
        memcpy(g,f1,z1);
        g[3]=(uint8_t)(version==escv?base:escv); /* CLAUDE 2026-12-17 (lane R2): was version +- 2 */
        wr32(g+12,kolmo_crc32c(kolmo_crc32c(kolmo_crc32c(0,g,12),g+16,z1-16),x,n));
        memset(back,0,n);
        int r=b4_unpack(g,z1,back,n,1);
        if(version==base) check(r!=0,"F version 1/2 frame relabelled 3/4 refused",version,(unsigned long)r); /* CLAUDE 2026-12-17 (lane R2): was version <= 2 */
        else {
            check(r!=0,"F version 3/4 frame relabelled 1/2 refused",version,0); /* CLAUDE 2026-12-17 (lane I): was "refused or exact" */
            frelabel_same+=r==0;
        }
        for(int k=0;k<3;k++) { /* cuts: one byte short, somewhere in the payload, anywhere */
            size_t len=k==0?z1-1:k==1?16+(size_t)(rnd()%(z1-16)):(size_t)(rnd()%z1);
            uint8_t *h=xmalloc(len); /* exact size: ASan catches a read past the frame */
            memcpy(h,f1,len);
            check(b4_unpack(h,len,back,n,1)!=0,"F cut frame refused",len,z1);
            free(h);
        }
        /* CLAUDE 2026-12-18 (lane L): relabelled to the other LAYOUT (1 <-> 5, 3 <-> 6), CRC recomputed: refused
         * (lanes/R2-verify.md finding 5). A P4J1 frame with a column has coder 0 in it, which P4J2 refuses; one
         * without a column is valid only as P4J1; a P4J2 frame has a coder byte that P4J1 requires to be 0. */
        memcpy(g,f1,z1);
        g[3]=(uint8_t)(version==1?5:version==3?6:version==5?1:3);
        wr32(g+12,kolmo_crc32c(kolmo_crc32c(kolmo_crc32c(0,g,12),g+16,z1-16),x,n));
        check(b4_unpack(g,z1,back,n,1)!=0,"F frame relabelled to the other layout (1<->5, 3<->6) refused",version,0);
        free(g);
        fdamaged+=5; /* CLAUDE 2026-12-18 (lane L): was 4 (the layout relabelling above) */
    }
    char ml[96]=""; /* block modes */
    for(int m=0;m<9;m++) if(modes>>m&1) { strcat(ml,ml[0]?"+":""); strcat(ml,mode_name[m]); }
    printf("F %-7s n=%-9u policy=%-2d %s%-14s v%u blocks=%s longest=%zu escapes=%u frame=%zu\n",kind,n,policy,
           force?"forced ":"trial  ",force?mode_name[method]:"",version,ml,longest,big,z1);
    fflush(stdout);
    fcases++;
done:
    free(f1); free(f4); free(back);
}
static int policies[6]={7,8,9,10,11,12},npol=6;
/* groups of z zeros and one byte r in 1..252 (no ESCAPE byte 253 of the copy prefilter, never 0), k groups: the
 * BWT column holds exactly z*k zeros in one run (every suffix that starts after the first zero of a group is
 * preceded by 0, and these suffixes are adjacent in sorted order); n = (z+1)*k */
static unsigned make_pairs(uint8_t *x,unsigned z,unsigned k) {
    unsigned n=0;
    for(unsigned i=0;i<k;i++) {
        for(unsigned j=0;j<z;j++) x[n++]=0;
        x[n++]=(uint8_t)(1+rnd()%252);
    }
    return n;
}
/* A block that the copy prefilter (copy.h) reduces to a string whose BWT column has one long run: segments of
 * 600 "0 r" pairs (r in 1..100, A = 1200 bytes) each followed by a copy of the segment's first 191 bytes. The
 * prefilter keeps the segment and the copy's first 6 bytes as literals and replaces the other 185 bytes by the
 * token 253, 122 (one length byte, 185 - 64 + 1). In the reduced string every r is preceded by 0, and the token
 * bytes (122, 253) sort after every r, so all suffixes that start with an r are adjacent and preceded by 0: one
 * run of 603 zeros per segment. Reduced/input = 1208/1391, below the 7/8 the frame requires. The run is the
 * first multiple of 603 at or above l, or what fits in 32 MiB (about 14.5 M). */
static unsigned make_copyrun(uint8_t *x,unsigned l) {
    unsigned n=0,run=0;
    while(run<l && n+1391<=(1u<<25)) {
        unsigned at=n;
        for(int i=0;i<600;i++) { x[n++]=0; x[n++]=(uint8_t)(1+rnd()%100); }
        memcpy(x+n,x+at,191); n+=191;
        run+=603;
    }
    return n;
}
static void frames(void) {
    unsigned L[8]={RF_RUN_MAX,RF_RUN_MAX+1,RF_RUN_MAX+2,(1u<<24)+5,1u<<25},nl=5;
    const char *env=getenv("LR_LENGTHS");
    if(env) { nl=0; for(char *e=(char *)env;*e && nl<8;) { L[nl++]=(unsigned)strtoul(e,&e,0); while(*e==' ') e++; } }
    uint8_t *x=xmalloc((size_t)1<<26);
    for(unsigned k=0;k<nl;k++) {
        unsigned l=L[k];
        if(l>(1u<<25)) continue;
        /* "byte": l bytes of 'a' */
        memset(x,'a',l);
        struct { int force; unsigned method,lag; int prefilter; } c[]={
            {0,0,0,0},{1,RAW,0,0},{1,DIRECT_RUN,0,0},{1,COLUMN,0,0},{1,DIFFERENCE,1,0},{1,DIFFERENCE,32,0},
            {1,STATIC,0,0},{1,DELTA,0,0},{1,MEAN,0,0},{1,COLUMN,0,1}};
        for(unsigned j=0;j<sizeof c/sizeof *c;j++)
            for(int q=0;q<npol;q++) frame_case("byte",x,l,policies[q],c[j].force,c[j].method,c[j].lag,c[j].prefilter);
        /* "pairs": a column run of exactly l zeros when z*k = l fits, else the nearest below */
        unsigned z=1,kk=l;
        if(2*(size_t)l>((size_t)1<<25)) { z=3; kk=l/3; }
        if(4*(size_t)kk>((size_t)1<<25) && z==3) kk=(1u<<25)/4; /* 32 MiB: a run of 24 MiB */
        unsigned n=make_pairs(x,z,kk);
        for(int q=0;q<npol;q++) frame_case("pairs",x,n,policies[q],0,0,0,0);
        /* "copy": COPIED_COLUMN with a long run in its reduced column (make_copyrun(); at most about 14.5 M in a
         * 32 MiB block, so the run is min(l, that)); the trial's choice and the forced COLUMN with the prefilter */
        n=make_copyrun(x,l);
        for(int q=0;q<npol;q++) frame_case("copy",x,n,policies[q],0,0,0,0);
        for(int q=0;q<npol;q++) frame_case("copy",x,n,policies[q],1,COLUMN,0,1);
    }
    free(x);
}
static void files(int argc,char **argv,int from) {
    for(int i=from;i<argc;i++) {
        FILE *fp=fopen(argv[i],"rb");
        if(!fp) { printf("cannot open %s\n",argv[i]); failures++; continue; }
        fseek(fp,0,SEEK_END);
        long sz=ftell(fp);
        fseek(fp,0,SEEK_SET);
        if(sz<0 || (unsigned long)sz>(128ul<<20)) { fclose(fp); printf("skip %s (size)\n",argv[i]); continue; }
        uint8_t *x=xmalloc((size_t)sz);
        size_t got=fread(x,1,(size_t)sz,fp);
        fclose(fp);
        check(got==(size_t)sz,"read file",got,(unsigned long)sz);
        const char *base=strrchr(argv[i],'/');
        base=base?base+1:argv[i];
        for(int q=0;q<npol;q++) frame_case(base,x,(unsigned)sz,policies[q],0,0,0,0);
        free(x);
    }
}
int main(int argc,char **argv) {
    const char *what=argc>1?argv[1]:"frames";
    const char *env=getenv("LR_POLICIES");
    if(env) { npol=0; for(char *e=(char *)env;*e && npol<6;) { policies[npol++]=(int)strtol(e,&e,10); while(*e==' ') e++; } }
    if(strcmp(what,"files")) {
        unit_wide();
        unit_runs();
        unit_crafted();
    }
    if(!strcmp(what,"frames")) frames();
    if(strcmp(what,"unit")) files(argc,argv,2);
    if(fcases) {
        printf("F coverage: cases whose coded string held a run of at least 2^23-1 bytes, per mode and policy 7..12"
               " (run coder | PJM)\n");
        for(int m=0;m<9;m++) {
            unsigned long t=0;
            for(int q=0;q<6;q++) t+=cover_runs[m][q]+cover_pjm[m][q];
            if(!t) continue;
            printf("  %-14s",mode_name[m]);
            for(int q=0;q<6;q++) printf(" %lu|%lu",cover_runs[m][q],cover_pjm[m][q]);
            printf("\n");
        }
    }
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define LR_SAN " [ASan+UBSan build]"
#endif
#endif
#ifndef LR_SAN
#define LR_SAN ""
#endif
    printf("longrun_test %s: %lu frame cases (%lu with escapes, %lu damaged frames refused; %lu version 3/4 frames accepted when relabelled 1/2, must be 0), %lu checks, %lu failures%s\n",
           what,fcases,fescaped,fdamaged,frelabel_same,checks,failures,LR_SAN);
    return failures?1:0;
}
