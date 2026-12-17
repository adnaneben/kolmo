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
/* CLAUDE 2026-12-17 (lane B): two new fields. `trial` marks a block of policy B4_TRIAL: its mode is chosen by
 * trial() inside the encode job instead of by choose() in plan_encode(). `flat` is set by trial() when the
 * sample looked incompressible in every mode; such a block is then only offered to the long-copy prefilter and
 * stored RAW without a suffix sort when the prefilter does not pass. Neither field is written to the frame. */
/* CLAUDE 2026-12-17 (lane C): four more fields for the P4J1 frame (policy B4_P4J). `j` marks a P4J1 block: its
 * column modes are coded by encode_column_j() and decoded with its sampled rows. `nrows` and `rows` are the
 * block's sampled rows (rows[0] is the primary; 0 rows for modes without a column); they are written to the
 * P4J1 entry. `inner` is the thread count the decoder gives this block's inverse (P4J1 has at most four blocks,
 * so with more threads than blocks the threads go inside the block). P4B1 blocks keep j = nrows = 0. */
typedef struct {
    const uint8_t *in;
    uint8_t *out;
    unsigned n,z,method,lag,primary;
    int auto_mode,failed,trial,flat;
    int j,inner;
    unsigned nrows;
    int32_t rows[16];
} Block;
enum { HEADER=16, ENTRY=8, SMALL=1<<20, LARGE=1<<22, MAX_BLOCKS=B4_MAX/SMALL };
/* CLAUDE 2026-12-17 (lane C): P4J1 frame constants (FORMAT.md).
 *  J_BIG       largest block: 32 MiB. One block when n <= J_BIG, else ceil(n/J_BIG) equal blocks.
 *  J_ROWS8     column length from which a block stores 8 sampled rows (64 KiB; below it 1 row, the primary:
 *              the inverse of a small block is cheap, and 28 more bytes would cost about 0.2-1% of the 16 KB
 *              panel files' output);
 *  J_ROWS16    column length from which a block stores 16 rows (16 MiB; in the p4b probe 16 chains were the
 *              fastest at 32 MiB, 8 at 4 MiB; understand/p4b.md 3.8).
 *  J_ENTRY     fixed part of a P4J1 entry (u32 length, mode, lag, row count, zero byte); each row adds 4 bytes.
 * The test build (-DP4J_TEST_SCALE, equiv_test part 5) shrinks the three sizes so that small random inputs take
 * the multi-block and 16-row paths; such frames are for tests only (a normal build refuses them: the block size
 * in the header must be the one J_BIG gives). */
#ifdef P4J_TEST_SCALE
enum { J_BIG=1<<18, J_ROWS8=1<<10, J_ROWS16=1<<16 };
#else
enum { J_BIG=1<<25, J_ROWS8=1<<16, J_ROWS16=1<<24 };
#endif
enum { J_ENTRY=8, J_MAX_ROWS=16, J_ENTRY_MAX=J_ENTRY+4*J_MAX_ROWS };
static const uint8_t J_MAGIC[4]={'P','4','J',1};
/* rows stored for a column of m bytes */
static unsigned j_rows(unsigned m) {
    return m<J_ROWS8?1u:m<J_ROWS16?8u:16u;
}
/* number of blocks and block size of an n-byte input */
static unsigned j_count(size_t n) {
    return (unsigned)((n+J_BIG-1)/J_BIG);
}
static unsigned j_block(size_t n) {
    unsigned count=j_count(n);
    return count?(unsigned)((n+count-1)/count):0;
}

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

/* ===== CLAUDE 2026-12-17 (lane B): choose the block mode by trial (policy B4_TRIAL) ===========================
 *
 * Why. choose() above guesses the mode from 4,096 sampled byte pairs and never codes anything. Under policy 4
 * the guess cost a lot on four panel files (exact per-block table of every mode: probe mode_oracle.c, lanes/B.md):
 *  - akiyo_cif.y4m: DELTA on all 11 blocks, 21.0 MB, where the plain column gives 11.0 MB (DELTA is about 1.93 MB
 *    per 4 MiB block against 1.00 MB for the column: the video frames repeat, the column sees it, order-0 cannot);
 *  - AppleGothic.ttf: DIFFERENCE lag 8 or 4 on all 4 blocks, 7.59 MB, against 4.65 MB for the column;
 *  - img8 hubble: DELTA, 1.62 MB, against 1.40 MB (column) and 1.38 MB (DIFFERENCE lag 1);
 *  - an esc50 audio clip: DELTA, 49,614 B, against 25,252 B (column) and 20,306 B (DIFFERENCE lag 2).
 * Over the 30 panel files the order-0 modes STATIC, DELTA and MEAN never won by more than 0.01%; the lane
 * difference won where choose() did not pick it (esc50 lag 2: -20%; population-i64 lag 8: -41%; hubble lag 1:
 * -1.3%) and lost where it did (AppleGothic: +26% to +46% per block).
 *
 * What. Policy B4_TRIAL replaces the guess by a measurement, inside the block's encode job:
 *  - blocks of at most TRIAL_EXACT = 128 KiB: exact_trial() codes the block for real in each candidate mode,
 *    with Codex's own encode() (forced mode), and keeps the smallest output; nothing is coded twice;
 *  - larger blocks: trial() codes a sample of the block for real, with the same stages the encoder uses, picks
 *    a mode, and encode() then codes the block once in that mode:
 *     - the sample: 16 chunks of s/16 bytes spread evenly over the block, s = max(n/64, 32 KiB) (64 KiB of a
 *       4 MiB block);
 *     - order-0 histograms of the sample (one pass): raw bytes, lane differences for lags 1, 2, 4, 8, 16 and 32
 *       (lag 1 is DELTA's residual) and MEAN's residual; their entropies (integer log2, h0_bytes()) price STATIC,
 *       DELTA and MEAN, plus 1/128 for KRANS's tables and rounding (KRANS came out 0.1-0.7% above the entropy);
 *     - COLUMN: suffix sort + run coder of the sample (column_cost());
 *     - DIFFERENCE: the same after the lane delta of the one lag whose order-0 entropy is smallest (one sort
 *       instead of six; on the panel that lag was the best lag of every block where a lag won);
 *     - DIRECT_RUN: the run coder on the raw sample.
 * Challengers first, so that most blocks sort nothing: the sample is only sorted when some mode other than
 * COLUMN could win, that is, when the best lag's entropy is at least 1/32 below the raw bytes' (DIFFERENCE,
 * and then the order-0 modes too), when at least half of the sample's bytes equal their predecessor
 * (DIRECT_RUN), or when the order-0 entropy is at least 31/32 of the sample (possibly incompressible, see
 * `flat`). Otherwise the block is COLUMN at once; on the panel that is webster, the executables, the weights,
 * the parquet and sqlite files, xml and the logs (about 1 instruction per byte for the histograms).
 * COLUMN is the default. Another mode replaces it only when it is decisively smaller on the sample, because a
 * sample cannot see repeats that are far apart and the column profits most from those: DIFFERENCE and
 * DIRECT_RUN must be 5% smaller (akiyo: lag 1 was 2-3% smaller on the sample but 9% larger on the whole
 * block), the order-0 modes 15% smaller. A block whose column sample is at least 31/32 of the sample, and
 * whose order-0 entropy is too, is marked `flat` (see Block).
 *
 * Costs (instructions retired per block byte, one thread, trial_probe.c): about 1 for blocks without a
 * challenger, 7-14 for 4 MiB blocks with one (akiyo 13.6, the zip 10.4, owid_co2.db 8.5). It saves the full
 * sort and run coding of incompressible blocks (the stored zip of the panel: 645 -> 26 encode instructions per
 * byte) and costs a full sort on the blocks that policy 4 sent to KRANS by mistake (akiyo, hubble, esc50),
 * where the column is much smaller.
 *
 * Bytes depend only on the block: integer arithmetic only, no floating point, no thread or CPU dependence. */
enum { TRIAL_EXACT=1<<17, TRIAL_MIN=1<<15, TRIAL_CHUNKS=16, COPY_TRIAL=1<<17, COPY_TRIAL_MAX=1<<20 };
/* log2(x) in 16.16 fixed point, x >= 1, by repeated squaring: exact integer arithmetic, same on every CPU */
static uint32_t lg16(uint64_t x) {
    unsigned e=63-(unsigned)__builtin_clzll(x);
    uint64_t m=e<=31?x<<(31-e):x>>(e-31);
    uint32_t frac=0;
    for(int i=15;i>=0;i--) {
        m=(m*m)>>31;
        if(m>=(UINT64_C(1)<<32)) { m>>=1; frac|=1u<<i; }
    }
    return (e<<16)|frac;
}
/* order-0 code length of a histogram of n symbols, in bytes (rounded up) */
static unsigned h0_bytes(const unsigned h[256],unsigned n) {
    if(!n) return 0;
    uint64_t bits=(uint64_t)n*lg16(n);
    for(int c=0;c<256;c++) if(h[c]) bits-=(uint64_t)h[c]*lg16(h[c]);
    return (unsigned)((bits+(UINT64_C(1)<<19)-1)>>19);
}
/* Order-0 statistics shared by trial() and exact_trial(): k chunks of len bytes at p (the lane delta restarts at
 * each chunk, as encode() restarts it at each block). */
typedef struct { unsigned eraw,ed[6],best_lag,o0,o0mode,same; } Stats;
static void stats(const uint8_t *smp,unsigned k,unsigned len,Stats *st) {
    unsigned hr[256]={0},hd[6][256]={{0}},hm[256]={0},s=k*len;
    for(unsigned c=0;c<k;c++) {
        const uint8_t *p=smp+(size_t)c*len;
        for(unsigned i=0;i<len;i++) {
            hr[p[i]]++;
            for(unsigned j=0;j<6;j++) hd[j][(uint8_t)(p[i]-(i>=(1u<<j)?p[i-(1u<<j)]:0))]++;
            hm[(uint8_t)(p[i]-(i<3?0:avg(p+i)))]++;
        }
    }
    st->eraw=h0_bytes(hr,s); st->best_lag=0;
    for(unsigned j=0;j<6;j++) { st->ed[j]=h0_bytes(hd[j],s); if(st->ed[j]<st->ed[st->best_lag]) st->best_lag=j; }
    unsigned emean=h0_bytes(hm,s);
    st->o0=st->eraw; st->o0mode=STATIC;
    if(st->ed[0]<st->o0) { st->o0=st->ed[0]; st->o0mode=DELTA; }
    if(emean<st->o0) { st->o0=emean; st->o0mode=MEAN; }
    st->o0+=s/128+32; /* KRANS tables and rounding */
    st->same=hd[0][0]; /* bytes equal to their predecessor (lag-1 difference 0) */
}
static unsigned trial_sample(unsigned n) {
    unsigned s=n/64<TRIAL_MIN?TRIAL_MIN:n/64;
    return s/TRIAL_CHUNKS*TRIAL_CHUNKS;
}
/* suffix sort + run coder bytes of x[0..m) (m when the coder does not shrink it); 0 on allocation failure */
static unsigned column_cost(const uint8_t *x,unsigned m,int32_t *order,uint8_t *col,uint8_t *dst) {
    int32_t primary=0;
    if(!m) return 1;
    if(b4_forward(x,col,order,(int)m,LARGE,&primary,1)) return 0;
    unsigned z=(unsigned)runs_fast(col,NULL,m,dst,NULL,m);
    return z?z:m;
}
/* a < b*num/den */
static int beats(unsigned a,unsigned b,unsigned num,unsigned den) {
    return (uint64_t)a*den<(uint64_t)b*num;
}
/* The sampled trial, for blocks of more than TRIAL_EXACT bytes (see the comment above). Sets method, lag, flat. */
static void trial(Block *b) {
    const uint8_t *x=b->in;
    unsigned n=b->n;
    b->method=COLUMN; b->lag=0; b->flat=0;
    unsigned s=trial_sample(n),k=TRIAL_CHUNKS,len=s/k;
    uint8_t *buf=malloc(4*(size_t)s);
    int32_t *order=malloc(4*(size_t)s+4);
    if(!buf || !order) { free(buf); free(order); b->failed=1; return; }
    uint8_t *smp=buf,*v=buf+s,*col=buf+2*(size_t)s,*dst=buf+3*(size_t)s;
    for(unsigned c=0;c<k;c++) {
        unsigned at=(unsigned)((uint64_t)(2*c+1)*n/(2*k))-len/2;
        if(at+len>n) at=n-len;
        memcpy(smp+(size_t)c*len,x+at,len);
    }
    Stats st;
    stats(smp,k,len,&st);
    /* Challengers (see the comment above). Without one the block is COLUMN and nothing is sorted. */
    int try_diff=(uint64_t)st.ed[st.best_lag]*32<=(uint64_t)st.eraw*31;
    int try_run=(uint64_t)st.same*2>=s;
    int maybe_flat=(uint64_t)st.o0*32>=(uint64_t)s*31;
    unsigned best=COLUMN,cost=0,lag=0;
    if(!try_diff && !try_run && !maybe_flat) goto done;
    cost=column_cost(smp,s,order,col,dst);
    if(!cost) goto fail;
    if(try_diff) {
        unsigned L=1u<<st.best_lag,q=0;
        for(unsigned c=0;c<k;c++) { /* Codex's lane order (encode()), per chunk */
            const uint8_t *p=smp+(size_t)c*len;
            for(unsigned lane=0;lane<L;lane++)
                for(unsigned i=lane;i<len;i+=L) v[q++]=(uint8_t)(p[i]-(i>=L?p[i-L]:0));
        }
        unsigned d=column_cost(v,s,order,col,dst);
        if(!d) goto fail;
        if(beats(d,cost,19,20)) { best=DIFFERENCE; cost=d; lag=L; }
    }
    if(try_run) {
        unsigned r=(unsigned)runs_fast(smp,NULL,s,dst,NULL,s);
        if(!r) r=s;
        if(beats(r,cost,19,20)) { best=DIRECT_RUN; cost=r; lag=0; }
    }
    if((try_diff || maybe_flat) && beats(st.o0,cost,17,20)) { best=st.o0mode; lag=0; }
    else if(best==COLUMN && maybe_flat && (uint64_t)cost*32>=(uint64_t)s*31) b->flat=1;
done:
    b->method=best; b->lag=lag;
    free(buf); free(order);
    return;
fail:
    free(buf); free(order);
    b->failed=1;
}
/* CLAUDE 2026-12-17 B4 (lane B): the exact trial, for blocks of at most TRIAL_EXACT bytes. Each candidate is
 * coded in full by Codex's own encode() with the mode forced (attempt()), into one of two n-byte buffers; the
 * smallest output wins (ties: the earlier candidate) and is copied to the block's output. Candidates:
 *  1. COLUMN with Codex's copy prefilter (auto_mode 3: COPIED_COLUMN, or COPIED for diffuse output, when the
 *     reduced block passes Codex's 7/8 test; otherwise this already is the plain column);
 *  2. the plain COLUMN, only when 1 took a copy mode (this is the copy decision, made exactly);
 *  3. DIFFERENCE with the lane of lowest order-0 entropy, when that entropy is below the raw bytes';
 *  4. DIRECT_RUN (only the run coder, cheap);
 *  5. the best order-0 mode (STATIC, DELTA or MEAN; KRANS, cheap), when its entropy estimate is within 1/16 of
 *     the best so far.
 * Before (sampled trial for every block, then a second, full encode): a 16 KiB log block was sorted five times
 * (sample column and difference, copy_pays()'s two columns, the final column); now two or three times. Each
 * attempt is a complete P4B1 block encoding, so any winner decodes with Codex's decoder unchanged. */
static void encode(void *ctx,int id,int worker);
static Block attempt(const Block *b,unsigned method,unsigned lag,int copy,uint8_t *out) {
    /* CLAUDE 2026-12-17 (lane C): .j carries the frame kind into the attempt (P4J1 column path and rows) */
    Block t={.in=b->in,.out=out,.n=b->n,.method=method,.lag=lag,.auto_mode=copy?3:0,.j=b->j};
    encode(&t,0,0);
    return t;
}
static void exact_trial(Block *b) {
    unsigned n=b->n;
    if(n<64) { b->method=RAW; b->z=n; memcpy(b->out,b->in,n); return; } /* as choose(), then encode() */
    Stats st;
    stats(b->in,1,n,&st);
    uint8_t *buf=malloc(2*(size_t)n);
    if(!buf) { b->failed=1; return; }
    uint8_t *cur=buf,*alt=buf+n,*swap;
    Block best=attempt(b,COLUMN,0,n>=1024,cur),t;
    if(best.failed) goto fail;
#define P4J_TRY(METHOD,LAG,COPY) do { \
        t=attempt(b,METHOD,LAG,COPY,alt); \
        if(t.failed) goto fail; \
        if((uint64_t)t.z+4*t.nrows<(uint64_t)best.z+4*best.nrows) { best=t; swap=cur; cur=alt; alt=swap; } \
    } while(0)
    if(best.method==COPIED || best.method==COPIED_COLUMN) P4J_TRY(COLUMN,0,0);
    if(st.ed[st.best_lag]<st.eraw) P4J_TRY(DIFFERENCE,1u<<st.best_lag,0);
    P4J_TRY(DIRECT_RUN,0,0);
    if((uint64_t)st.o0*16<=(uint64_t)best.z*17) P4J_TRY(st.o0mode,0,0);
#undef P4J_TRY
    b->method=best.method; b->lag=best.lag; b->primary=best.primary; b->z=best.z;
    /* CLAUDE 2026-12-17 (lane C): the comparison above counts a P4J1 block's rows (4 bytes each, they are in
     * its entry); P4B1 blocks have none, so their choice is unchanged. The winner's rows go with it. */
    b->nrows=best.nrows; memcpy(b->rows,best.rows,sizeof b->rows);
    memcpy(b->out,cur,best.z);
    free(buf);
    return;
fail:
    free(buf);
    b->failed=1;
}
/* CLAUDE 2026-12-17 B2 (lane B): does the long-copy prefilter pay on this block? Codex's rule takes the reduced block
 * whenever it is at most 7/8 of the block. The exact table (mode_oracle.c) showed that this loses on as many
 * blocks as it wins: silesia xml +2.3%, loghub-1m +0.8%, owid_co2.db about +1%, against fastq and genomics -1.7%,
 * flac-c-16k -4.6%, loghub-16k -3.5%, hold_highway.ttf -4.3%. Neither the reduction ratio nor match counts or
 * lengths separate the two groups, and a sample of chunks cannot judge it either (it cannot see the distant
 * source of a copy; lanes/B.md lists the failed estimators). What does work is a fair trial on the block's
 * first P = 128 KiB: the column of x[0..P) against the column of reduce()'s output for the same P bytes
 * (reduce() only copies from earlier positions, so both arms see exactly the same data). The copy is kept when
 * its column is smaller by more than 1/64 (+4 bytes for COPIED_COLUMN's length word). Measured with
 * prefix_probe.c on every panel block of at most 1 MiB where the prefilter passes: right on all of them
 * (xml-1m 7,532 vs 7,147 and loghub-1m 9,940 vs 9,973: no copy; hold_highway.ttf 13,711 vs 14,333: copy;
 * loghub_all's last 264 KB: no copy); with P = 256 KiB and a +4 byte margin it was right on the same blocks
 * at twice the cost, and with P = 128 KiB and no margin loghub-1m was wrong (+0.8%). Blocks of at most
 * TRIAL_EXACT bytes decide exactly instead (exact_trial()); blocks above COPY_TRIAL_MAX = 1 MiB keep Codex's
 * rule (plus the B3 prefix stop), where the trial would cost a few percent of the encode for about 1% on a
 * few blocks. The trial costs about two sorts of P bytes.
 * Returns 1 (copy), 0 (no copy) or -1 (allocation failure). order and col are free scratch of at least
 * 4*P+4 and P bytes. */
static int copy_pays(const uint8_t *x,unsigned n,int32_t *order,uint8_t *col) {
    unsigned P=n<COPY_TRIAL?n:COPY_TRIAL;
    uint32_t *dict=calloc(DICT,sizeof *dict);
    uint8_t *red=malloc(P),*dst=malloc(P);
    if(!dict || !red || !dst) { free(dict); free(red); free(dst); return -1; }
    unsigned mp=reduce(x,P,red,dict,P);
    free(dict);
    int verdict=1;
    if(mp) {
        unsigned cp=column_cost(x,P,order,col,dst),cc=column_cost(red,mp,order,col,dst);
        if(!cp || !cc) verdict=-1;
        else verdict=(uint64_t)cc+cc/64+4<=cp;
    }
    free(red); free(dst);
    return verdict;
}
/* ===== end of lane B's trial code; encode() below marks where it is used ===================================== */

/* ===== CLAUDE 2026-12-17 (lane C): the column modes of a P4J1 block =========================================
 *
 * Same decisions and the same stages as Codex's column path in encode() below (copy prefilter with lane B's B2/B3
 * rules, lane delta for DIFFERENCE, suffix sort, run coder, COPIED/COPIED_COLUMN/RAW fallbacks), with two
 * differences:
 *  - the sort records R = j_rows(m) sampled rows, at text positions k*step, step = ceil(m/R) (FORMAT.md), so
 *    the decoder can walk R chains at once;
 *  - less memory, because P4J1 blocks are up to 32 MiB. Codex's path holds the sort order (4n), an n-byte
 *    column/scratch buffer u and, for the copy, an m-byte buffer for the coded column: 5n + m. Here:
 *     - the prefilter writes into the block's own output region b->out (n bytes, as Codex's code then copied it
 *       there anyway);
 *     - DIFFERENCE's lane delta is written into b->out too (copy and lag never meet: Codex's rule !b->lag);
 *     - the sort order is allocated after the prefilter, for the m bytes that are actually sorted (4m);
 *     - b4_forward_col() leaves the column in the first m bytes of the sort order, and the run coder of a
 *       COPIED_COLUMN block writes into bytes m..2m-1 of it (free once the column is out), so the reduced bytes
 *       in b->out survive for the COPIED fallback exactly as in Codex's code.
 *    Peak per block: 4m bytes plus the sorter's own buffers (sorter_heap()), against 5n + m + sorter before.
 * The chosen mode and the coded bytes are what Codex's path would give on the same block (same prefilter
 * decision, same column, same run coder); only the sampled rows differ (P4J1 entry). */
static int copy_pays_j(const uint8_t *x,unsigned n) {
    /* copy_pays() with its own scratch (P4J1 has no 4n order buffer at this point; P is at most 128 KiB) */
    unsigned P=n<COPY_TRIAL?n:COPY_TRIAL;
    int32_t *order=malloc(4*(size_t)P+4);
    uint8_t *col=malloc(P);
    int verdict=order && col?copy_pays(x,n,order,col):-1;
    free(order); free(col);
    return verdict;
}
static void encode_column_j(Block *b) {
    unsigned n=b->n,m=n;
    const uint8_t *src=b->in;
    int copied=0;
    b->nrows=0;
    if(b->auto_mode>=2 && !b->lag && n>=1024) {
        uint32_t *dict=calloc(DICT,sizeof *dict);
        if(!dict) { b->failed=1; return; }
        /* as Codex's path: the frame's acceptance cap (C7) and, under the trial, lane B's prefix stop (B3) */
        unsigned check=b->trial && n>=(1u<<18)?n/8:UINT32_MAX;
        unsigned z=reduce_until(b->in,n,b->out,dict,n*7/8-4,check);
        free(dict);
        int take=z && z+4<=n*7/8;
        if(take && b->trial && n<=COPY_TRIAL_MAX) { /* lane B's B2 */
            int pays=copy_pays_j(b->in,n);
            if(pays<0) { b->failed=1; return; }
            take=pays;
        }
        if(take) {
            m=z; src=b->out; copied=1;
            if(b->auto_mode>=3 && diffuse(src,m)) { b->method=COPIED; b->z=m; return; }
        } else if(b->flat) { b->z=0; return; } /* lane B's B1: stored by the caller's RAW fallback */
    }
    if(b->lag) { /* Codex's lane order, into b->out */
        unsigned k=0;
        for(unsigned lane=0;lane<b->lag;lane++)
            for(unsigned i=lane;i<n;i+=b->lag) b->out[k++]=(uint8_t)(b->in[i]-(i>=b->lag?b->in[i-b->lag]:0));
        src=b->out;
    }
    int32_t *order=malloc(4*(size_t)m);
    if(!order) { b->failed=1; return; }
    unsigned R=j_rows(m),step=(m+R-1)/R;
    if(b4_forward_col(src,order,(int)m,(int)step,b->rows,1)) { free(order); b->failed=1; return; }
    uint8_t *col=(uint8_t *)order;
    if(copied) {
        uint8_t *coded_col=col+m;
        unsigned coded=(unsigned)runs_fast(col,NULL,m,coded_col,NULL,m);
        if(coded && coded+4<m) {
            b->method=COPIED_COLUMN;
            write32(b->out,m);
            memcpy(b->out+4,coded_col,coded);
            b->z=coded+4;
            b->nrows=R;
        } else {
            b->method=COPIED; b->z=m;
        }
    } else {
        b->z=(unsigned)runs_fast(col,NULL,m,b->out,NULL,m);
        b->nrows=R;
    }
    b->primary=b->nrows?(unsigned)b->rows[0]:0;
    free(order);
}
/* ===== end of lane C's encoder part =========================================================================== */

static void encode(void *ctx,int id,int worker) {
    (void)worker;
    Block *b=(Block *)ctx+id;
    unsigned n=b->n;
    if(b->trial) { /* CLAUDE 2026-12-17 (lane B): policy B4_TRIAL picks the mode here, in the worker */
        if(n<=TRIAL_EXACT) { exact_trial(b); return; } /* B4: small blocks are coded and chosen exactly */
        trial(b);
        if(b->failed) return;
    }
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
        /* CLAUDE 2026-12-17 (lane C): a P4J1 block takes the lower-memory column path with sampled rows */
        if(b->j) { encode_column_j(b); goto raw; }
        int32_t *order=malloc(4*(size_t)n);
        uint8_t *u=malloc(n);
        if(!order || !u) { free(order); free(u); b->failed=1; return; }
        const uint8_t *src=b->in;
        unsigned m=n;
        if(b->auto_mode>=2 && !b->lag && n>=1024) {
            uint32_t *dict=calloc(DICT,sizeof *dict);
            if(!dict) { b->failed=1; free(order); free(u); return; }
            /* CLAUDE 2026-12-17 C7: reduce() stops once its output can no longer pass the test below
             * (z+4<=n*7/8; n>=1024 here, so n*7/8-4 does not wrap); it then returns 0, as for "no gain".
             * CLAUDE 2026-12-17 B3 (lane B): under B4_TRIAL, blocks of at least 256 KiB also take the prefix
             * test at n/8 (copy.h, reduce_until()); other policies never do (check = UINT32_MAX). */
            unsigned check=b->trial && n>=(1u<<18)?n/8:UINT32_MAX;
            unsigned z=reduce_until(src,n,u,dict,n*7/8-4,check);
            free(dict);
            int take=z && z+4<=n*7/8;
            if(take) {
                m=z;
                memcpy(b->out,u,m);
                /* CLAUDE 2026-12-17 B2 (lane B): under B4_TRIAL a block of at most 1 MiB keeps the copy only if
                 * the fair prefix trial says it pays (copy_pays(); order and u are free scratch here). */
                if(b->trial && n<=COPY_TRIAL_MAX) {
                    int pays=copy_pays(b->in,n,order,u);
                    if(pays<0) { b->failed=1; free(order); free(u); return; }
                    if(!pays) { take=0; m=n; }
                }
            }
            if(take) {
                src=b->out;
                if(b->auto_mode>=3 && diffuse(src,m)) {
                    free(order); free(u);
                    b->method=COPIED; b->z=m;
                    return;
                }
            } else if(b->flat) {
                /* CLAUDE 2026-12-17 B1 (lane B): the trial found the block incompressible and the prefilter
                 * found no long repeats either: store it (RAW, by the fallback at the end of encode()) without
                 * sorting it. Policy 4 sorted and run-coded such blocks and then stored them anyway. */
                free(order); free(u);
                b->z=0;
                goto raw;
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
raw: /* CLAUDE 2026-12-17 (lane B): label for B1 above; the fallback itself is Codex's */
    /* CLAUDE 2026-12-17 (lane C): a P4J1 block's rows count against it (4 bytes each in its entry); P4B1 blocks
     * have nrows = 0, so their test is Codex's b->z>=n. */
    if(!b->z || (uint64_t)b->z+4*b->nrows>=n) {
        b->method=RAW; b->lag=b->primary=0; b->nrows=0;
        memcpy(b->out,b->in,n);
        b->z=n;
    }
}
/* CLAUDE 2026-12-17 (lane C): the inverse of one block's column of m bytes. A P4J1 block passes its R sampled
 * rows, step = ceil(m/R), and the block's share of the threads (`inner`), so b4_inverse() walks R chains
 * interleaved (also with one thread). A P4B1 block passes Codex's single row and step exactly as before. */
static int invert(const Block *b,const uint8_t *col,uint8_t *dst,int32_t *a,unsigned m) {
    if(b->j) return b4_inverse(col,dst,a,(int)m,(int)((m+b->nrows-1)/b->nrows),b->rows,b->inner);
    int32_t row=(int32_t)b->primary;
    return b4_inverse(col,dst,a,(int)m,LARGE,&row,1);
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
            int32_t *a=malloc(4*((size_t)m+1));
            t=malloc(m); /* CLAUDE 2026-12-17: runs_fast() below was runs() */
            /* CLAUDE 2026-12-17 (lane C): invert() was b4_inverse(t,t,a,(int)m,LARGE,&row,1) */
            if(!a || !t || !runs_fast(NULL,t,m,NULL,z+4,b->z-4) ||
               invert(b,t,t,a,m)) b->failed=1;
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
    int32_t *a=malloc(4*((size_t)n+1));
    uint8_t *t=b->lag?malloc(n):b->out;
    /* CLAUDE 2026-12-17 (lane C): invert() was b4_inverse(b->out,t,a,(int)n,LARGE,&row,1) */
    if(!a || !t || invert(b,b->out,t,a,n)) b->failed=1;
    if(!b->failed && b->lag) {
        unsigned k=0;
        for(unsigned lane=0;lane<b->lag;lane++)
            for(unsigned i=lane;i<n;i+=b->lag) b->out[i]=(uint8_t)(t[k++]+(i>=b->lag?b->out[i-b->lag]:0));
    }
    if(b->lag) free(t);
    free(a);
}
size_t b4_bound(size_t n) {
    /* CLAUDE 2026-12-17 (lane C): the larger of Codex's P4B1 bound and the P4J1 bound (each P4J1 entry at most
     * J_ENTRY_MAX = 72 bytes). For n below 1 MiB the P4J1 one is 64 bytes larger; at 128 MiB P4B1's is larger. */
    if(n>B4_MAX) return 0;
    size_t p4b=HEADER+n+ENTRY*((n+SMALL-1)/SMALL),p4j=HEADER+n+(size_t)J_ENTRY_MAX*j_count(n);
    return p4b>p4j?p4b:p4j;
}
static uint32_t check(const uint8_t *p,size_t z) {
    return kolmo_crc32c(kolmo_crc32c(0,p,12),p+HEADER,z-HEADER);
}
/* At each recursive sorter level the reduced length at most halves.
 * There are fewer classes than reduced suffixes whenever recursion occurs.
 * Count both integer buckets and round each type bitmap separately. */
/* CLAUDE 2026-12-17 (lane B): the sorter part of Codex's bound below, as a function, so that the trial's bound
 * can use it for the sample and the prefix too. Same formula (with lane A's second bitmap). */
static size_t sorter_heap(size_t n) {
    size_t sorter=256*2*sizeof(int32_t)+2*8*((n+63)/64);
    for(size_t m=n/2;m>1;m/=2)
        sorter+=(m-1)*2*sizeof(int32_t)+2*8*((m+63)/64);
    return sorter;
}
static size_t encode_task(const Block *b) {
    size_t n=b->n;
    if(b->j) {
        /* CLAUDE 2026-12-17 (lane C): a P4J1 block (always chosen by lane B's trial) has the same paths as a
         * B4_TRIAL block above, except that its column path is encode_column_j():
         *  - the prefilter writes into b->out (the caller's buffer) and holds only its dictionary;
         *  - then the sort order of m <= n bytes (4m) plus the sorter's buffers; the column and the coded column
         *    live inside the sort order;
         *  - B2 copy_pays_j() (TRIAL_EXACT < n <= COPY_TRIAL_MAX), before the sort order exists: its own order
         *    (4P+4) and column (P), copy_pays()'s two P-byte buffers and the larger of its dictionary and the
         *    sorter of P bytes.
         * exact_trial(), trial() and the KRANS modes as above. No n-byte staging buffer: b4_pack_limited() codes
         * P4J1 blocks in place in the caller's output when cap >= b4_bound(n), and adds n otherwise. */
        if(n<64) return 0;
        size_t dict=DICT*sizeof(uint32_t),sorter=sorter_heap(n);
        size_t column=4*n+sorter;
        if(n>=1024 && dict>column) column=dict;
        if(n>TRIAL_EXACT && n<=COPY_TRIAL_MAX) {
            size_t P=COPY_TRIAL,ps=sorter_heap(P),copyp=7*P+4+(ps>dict?ps:dict);
            if(copyp>column) column=copyp;
        }
        size_t krans=kolmo_krans_bound(n)+16*(n/8+2);
        size_t most=column>krans?column:krans;
        if(n<=TRIAL_EXACT) return 2*n+most;
        size_t s=trial_sample((unsigned)n),sample=8*s+4+sorter_heap(s);
        return sample>most?sample:most;
    }
    if(b->trial) {
        /* CLAUDE 2026-12-17 (lane B): a B4_TRIAL block's mode is only known inside the job, so its bound covers
         * every path the job can take:
         *  - any single mode (KRANS for STATIC/DELTA/MEAN; for COLUMN and DIFFERENCE Codex's 5n plus the larger of
         *    the sorter and the copy dictionary): `most`;
         *  - B4 exact_trial() (n <= TRIAL_EXACT): its two n-byte buffers on top of one attempt, which is one of
         *    the single modes above;
         *  - the sampled trial(): the sample and its copies v/col/dst (4s), the sort order (4s+4) and the sorter
         *    of s bytes; it frees all of it before the block is coded;
         *  - B2 copy_pays() (TRIAL_EXACT < n <= COPY_TRIAL_MAX), on top of the COLUMN path's 5n: two P-byte
         *    buffers plus the larger of its dictionary and the sorter of P bytes (counted as dict + the sorter of
         *    n, which is larger). */
        if(n<64) return 0;
        size_t dict=DICT*sizeof(uint32_t),sorter=sorter_heap(n);
        size_t column=5*n+(n>=1024 && sorter<dict?dict:sorter);
        size_t krans=kolmo_krans_bound(n)+16*(n/8+2);
        size_t most=column>krans?column:krans;
        if(n<=TRIAL_EXACT) return 2*n+most;
        size_t s=trial_sample((unsigned)n),sample=8*s+4+sorter_heap(s);
        if(n<=COPY_TRIAL_MAX) column+=2*(size_t)COPY_TRIAL+dict;
        if(column>most) most=column;
        return sample>most?sample:most;
    }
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
    /* CLAUDE 2026-12-17 (lane B): B4_TRIAL is accepted (was: policy>B4_MEAN refused) */
    /* CLAUDE 2026-12-17 (lane C): and B4_P4J (was: policy>B4_TRIAL refused) */
    if(!src || n>B4_MAX || (unsigned)policy>B4_P4J || threads<1 || threads>16) return SIZE_MAX;
    unsigned block=policy==B4_SMALL?SMALL:LARGE;
    size_t largest[16]={0};
    if(policy==B4_P4J) {
        /* CLAUDE 2026-12-17 (lane C): P4J1 blocks: j_count(n) equal blocks of j_block(n) bytes (one block up to
         * 32 MiB); the mode is chosen by lane B's trial inside the job, with B4_TRIAL's settings (auto_mode 3).
         * No staging buffer (see encode_task()), so the total is only the jobs' own heap. */
        block=j_block(n);
        if(j_count(n)>MAX_BLOCKS) return SIZE_MAX; /* only reachable in the -DP4J_TEST_SCALE build */
        for(unsigned i=0,at=0;at<n;i++,at+=block) {
            Block *b=jobs+i;
            *b=(Block){.in=src+at,.n=n-at<block?(unsigned)n-at:block,.auto_mode=3,.trial=1,.method=COLUMN,.j=1};
            reserve(largest,threads,encode_task(b));
        }
        size_t total=0;
        for(int j=0;j<threads;j++) total+=largest[j];
        return total;
    }
    for(unsigned i=0,at=0;at<n;i++,at+=block) {
        Block *b=jobs+i;
        if(policy==B4_TRIAL) {
            /* CLAUDE 2026-12-17 (lane B): 4 MiB blocks; trial() sets method and lag inside the encode job.
             * auto_mode 3 = Codex's policy-4 settings for the copy prefilter (and COPIED for diffuse output). */
            *b=(Block){.in=src+at,.n=n-at<block?(unsigned)n-at:block,.auto_mode=3,.trial=1,.method=COLUMN};
            reserve(largest,threads,encode_task(b));
            continue;
        }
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
/* CLAUDE 2026-12-17 (lane C): writes a P4J1 frame (FORMAT.md) from the planned jobs. When cap >= b4_bound(n)
 * the blocks are coded in place: block i gets out + T + i*block as its n_i-byte work area, T = HEADER + count *
 * J_ENTRY_MAX being the largest possible table. Afterwards the payloads are moved down behind the real table
 * (memmove, in block order: block i's destination ends at or before block i+1's work area, because every
 * payload is at most its block's size and the real table is at most T), then the table and the CRC are written.
 * With a smaller cap an n-byte staging buffer is used, as P4B1 always does, and the budget must cover it. */
static size_t pack_j(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int threads,size_t budget,size_t need,
                     Block *jobs) {
    unsigned count=j_count(n),block=j_block(n);
    size_t tmax=HEADER+(size_t)count*J_ENTRY_MAX;
    uint8_t *tmp=NULL,*base;
    if(cap>=tmax && cap-tmax>=n) base=out+tmax;
    else {
        if(need+n<need || need+n>budget) return 0;
        tmp=malloc(n?n:1);
        if(!tmp) return 0;
        base=tmp;
    }
    for(unsigned i=0;i<count;i++) jobs[i].out=base+(size_t)i*block;
    kolmo_par_for(threads,(int)count,encode,jobs);
    size_t table=HEADER,z;
    for(unsigned i=0;i<count;i++) {
        if(jobs[i].failed) { free(tmp); return 0; }
        table+=J_ENTRY+4*(size_t)jobs[i].nrows;
    }
    z=table;
    for(unsigned i=0;i<count;i++) {
        if(jobs[i].z>cap || z>cap-jobs[i].z) { free(tmp); return 0; }
        memmove(out+z,jobs[i].out,jobs[i].z);
        z+=jobs[i].z;
    }
    free(tmp);
    memcpy(out,J_MAGIC,4);
    write32(out+4,(unsigned)n);
    write32(out+8,block);
    uint8_t *p=out+HEADER;
    for(unsigned i=0;i<count;i++) {
        const Block *b=jobs+i;
        write32(p,b->z);
        p[4]=(uint8_t)b->method; p[5]=(uint8_t)b->lag; p[6]=(uint8_t)b->nrows; p[7]=0;
        p+=J_ENTRY;
        for(unsigned k=0;k<b->nrows;k++,p+=4) write32(p,(uint32_t)b->rows[k]);
    }
    write32(out+12,kolmo_crc32c(check(out,z),src,n));
    return z;
}
size_t b4_pack_limited(const uint8_t *src,size_t n,uint8_t *out,size_t cap,int policy,int threads,size_t budget) {
    Block jobs[MAX_BLOCKS];
    size_t need=plan_encode(src,n,policy,threads,jobs);
    if(!src || !out || cap<HEADER || need==SIZE_MAX || need>budget) return 0;
    if(policy==B4_P4J) return pack_j(src,n,out,cap,threads,budget,need,jobs); /* CLAUDE 2026-12-17 (lane C) */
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
/* CLAUDE 2026-12-17 (lane C): Codex's P4B1 bound, kept for prepare() so that P4B1 frames are refused exactly as
 * before (b4_bound() is now the larger of the P4B1 and P4J1 bounds). */
static size_t p4b_bound(size_t n) {
    return n>B4_MAX?0:HEADER+n+ENTRY*((n+SMALL-1)/SMALL);
}
/* CLAUDE 2026-12-17 (lane C): decode heap of one P4J1 block. Codex's figures (decode_task() below) plus the
 * inverse's n-byte copy of the column in `wide` mode (a symbol occurring more than 2^24 times, possible only in
 * a column of more than 2^24 bytes) when the column is inverted in place (COLUMN without lag, COPIED_COLUMN).
 * P4B1 blocks are at most 4 MiB and never need it. */
static size_t decode_task_j(const Block *b) {
    size_t n=b->n,dict=DICT*sizeof(uint32_t),wide=1u<<24;
    if(b->method==COLUMN || b->method==DIFFERENCE) return 4*(n+1)+(b->lag?n:n>wide?n:0);
    if(b->method==COPIED) return dict;
    if(b->method==COPIED_COLUMN) {
        size_t m=read32(b->in),links=4*(m+1)+(m>wide?m:0);
        return m+(links>dict?links:dict);
    }
    return 0;
}
/* CLAUDE 2026-12-17 (lane C): validation of a P4J1 frame (FORMAT.md); the counterpart of prepare() below. Every
 * field is checked before it is used: magic, length, the block size (must be j_block(n)), each entry inside the
 * frame, the reserved byte, the row count (0 for modes without a column, j_rows(m) for the column modes, where m
 * is the column length: the block length, or COPIED_COLUMN's stored length, which must pass Codex's own test
 * 0 < m, m + 4 <= n*7/8), every row in 1..m, Codex's per-mode length and lag rules, and that the payloads fill
 * the frame exactly. The inverse then checks that every chain ends on its stored row, and the CRC covers it all. */
static int prepare_j(const uint8_t *src,size_t z,size_t n,int threads,Block *jobs,size_t *need) {
    if(!src || n>B4_MAX || z<HEADER || z>b4_bound(n) || threads<1 || threads>16 ||
       memcmp(src,J_MAGIC,4) || read32(src+4)!=n) return -1;
    unsigned count=j_count(n),block=j_block(n);
    if(count>MAX_BLOCKS || read32(src+8)!=block) return -1;
    size_t pos=HEADER;
    uint32_t rows[MAX_BLOCKS][J_MAX_ROWS];
    for(unsigned i=0;i<count;i++) {
        if(z-pos<J_ENTRY) return -1;
        const uint8_t *p=src+pos;
        unsigned at=i*block,raw=n-at<block?(unsigned)n-at:block,R=p[6];
        if(p[7] || R>J_MAX_ROWS) return -1;
        pos+=J_ENTRY;
        if((z-pos)/4<R) return -1;
        jobs[i]=(Block){.n=raw,.z=read32(p),.method=p[4],.lag=p[5],.nrows=R,.j=1};
        for(unsigned k=0;k<R;k++) rows[i][k]=read32(src+pos+4*k);
        pos+=4*(size_t)R;
    }
    size_t largest[16]={0};
    for(unsigned i=0;i<count;i++) {
        Block *b=jobs+i;
        unsigned raw=b->n,len=b->z,mode=b->method,lag=b->lag,R=b->nrows;
        if(!len || len>z-pos || mode>MEAN || (mode==COPIED_COLUMN && len<9) || (mode==RAW?len!=raw:len>=raw)) return -1;
        if(mode==DIFFERENCE?(!lag || lag>32 || (lag&(lag-1))):lag!=0) return -1;
        b->in=src+pos;
        if(mode==COLUMN || mode==DIFFERENCE || mode==COPIED_COLUMN) {
            unsigned m=raw;
            if(mode==COPIED_COLUMN) {
                m=read32(b->in);
                if(!m || m>raw || (uint64_t)m+4>raw*7/8) return -1;
            }
            if(R!=j_rows(m)) return -1;
            unsigned step=(m+R-1)/R;
            if(1+(m-1)/step!=R) return -1;
            for(unsigned k=0;k<R;k++) {
                if(!rows[i][k] || rows[i][k]>m) return -1;
                b->rows[k]=(int32_t)rows[i][k];
            }
            b->primary=(unsigned)b->rows[0];
        } else if(R) return -1;
        if(mode==COPIED && (uint64_t)len+4>raw*7/8) return -1;
        reserve(largest,threads,decode_task_j(b));
        pos+=len;
    }
    if(pos!=z) return -1;
    *need=0;
    for(int j=0;j<threads;j++) *need+=largest[j];
    return (int)count;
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
    /* CLAUDE 2026-12-17 (lane C): p4b_bound() is Codex's b4_bound(), unchanged for P4B1 frames */
    if(!src || n>B4_MAX || z<HEADER || z>p4b_bound(n) || threads<1 || threads>16 ||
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
/* CLAUDE 2026-12-17 (lane C): P4B1 or P4J1, by the magic */
static int prepare_any(const uint8_t *src,size_t z,size_t n,int threads,Block *jobs,size_t *need) {
    if(src && z>=4 && !memcmp(src,J_MAGIC,4)) return prepare_j(src,z,n,threads,jobs,need);
    return prepare(src,z,n,threads,jobs,need);
}
size_t b4_decode_heap(const uint8_t *src,size_t z,size_t n,int threads) {
    Block jobs[MAX_BLOCKS];
    size_t need;
    return prepare_any(src,z,n,threads,jobs,&need)<0?SIZE_MAX:need; /* CLAUDE 2026-12-17 (lane C): was prepare() */
}
int b4_unpack(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads) {
    return b4_unpack_limited(src,z,out,n,threads,SIZE_MAX);
}
int b4_unpack_limited(const uint8_t *src,size_t z,uint8_t *out,size_t n,int threads,size_t budget) {
    Block jobs[MAX_BLOCKS];
    size_t need;
    int count=prepare_any(src,z,n,threads,jobs,&need); /* CLAUDE 2026-12-17 (lane C): was prepare() */
    if(!out || count<0 || need>budget) return -1;
    uint8_t *cursor=out;
    /* CLAUDE 2026-12-17 (lane C): a P4J1 frame has at most four blocks; with more threads than blocks each
     * block's inverse gets threads/count of them (nested kolmo_par_for; the bytes do not depend on it). */
    int inner=count>0 && threads/count>1?threads/count:1;
    for(int i=0;i<count;i++) { jobs[i].out=cursor; cursor+=jobs[i].n; jobs[i].inner=inner; }
    kolmo_par_for(threads,count,decode,jobs);
    for(int i=0;i<count;i++) if(jobs[i].failed) return -1;
    return read32(src+12)==kolmo_crc32c(check(src,z),out,n)?0:-1;
}
