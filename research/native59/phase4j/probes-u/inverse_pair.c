/* CLAUDE 2026-12-24 (lane U): PROTOTYPE, NOT CODEC CODE. phase4j/inverse.c of claude/p4j-sf (c7f28c23) plus lane U's
 * pair walk (b4_inverse_pair(), section "THE PAIR WALK" at the end; mask_walk2() mode 4). Kept here as the evidence of
 * lane U's go/no-go (lanes/U.md step 2: NO-GO, the whole inverse 1.06-1.32x p4j-sf's at 12-33 MB); built only by
 * probes-u/build.sh (inv_bench_u). phase4j/inverse.c is unchanged by lane U. */
/* CLAUDE 2026-12-17: copied from research/native59/phase4b/inverse.c at commit e998066d
 * (Codex, Phase 4B, P4B1) into phase4j, Claude's performance work on P4B1.
 * Unchanged unless a CLAUDE 2026-12-17 comment below says otherwise. */
/* SPDX-License-Identifier: Apache-2.0
 * Build LF in dense stripes. Each row can carry its byte and the low
 * 24 bits of the rank. Recover high bits from disjoint symbol ranges. */
#include "transform.h"
#include "inverse_pair.h" /* CLAUDE 2026-12-24 (lane U): the prototype copy of inverse.h (was "inverse.h", lane M) */
#include "algo/par.h"
#include <stdatomic.h> /* CLAUDE 2026-12-18 (lane M): the ruling-set walk's shared counters */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/* CLAUDE 2026-12-17 (lane C): LANES=4 (Codex's group size) replaced by MAX_LANES=16, the most chains one task
 * walks in lockstep (chains() below). */
enum { MOD=1<<24, MAX_TEAM=16, MAX_LANES=16 };
typedef struct {
    const uint8_t *src;
    const int32_t *rows;
    uint8_t *out;
    uint32_t *map;
    int n,step,count,tiles,wide,tasks; /* CLAUDE 2026-12-17 (lane C): tasks = number of chain groups */
    /* CLAUDE 2026-12-18 (lane M) M3: bins[MAX_TEAM*SUB]: SUB tiles per thread (was bins[MAX_TEAM], one per thread) */
    uint32_t starts[256],bins[MAX_TEAM*4][256];
    int bad[MAX_TEAM];
    /* CLAUDE 2026-12-18 (lane K) K3: wide mode only: tbl[k] = the byte whose LF range holds row k<<sh (see visit()) */
    int sh;
    uint8_t tbl[(1<<12)+2];
    /* CLAUDE 2026-12-18 (lane M) M1: compact mode (n > INV_COMPACT_MIN, see "Compact links" below): pk = the packed
     * entries (INV_W bits per row), chk = the per-block bases (256 per block of 2^INV_K rows), nblk blocks, cut into
     * ptiles tasks of whole blocks for the two counting passes. */
    uint8_t *pk;
    uint32_t *chk;
    int nblk,ptiles;
    /* CLAUDE 2026-12-24 (lane U): the pair table (b4_inverse_pair(), "THE PAIR WALK" below); NULL otherwise */
    uint8_t *pp;
} Jobs;

/* CLAUDE 2026-12-18 (lane M) M3: FOUR TILES PER TASK, IN LOCKSTEP. Was: one tile per thread (tiles = threads), each
 * counted (histogram) and ranked (links) by one loop, h[c]++ per byte. A BWT column is made of runs, and in a run every
 * h[c]++ waits for the previous one (a store, then a load of the same counter: about 5 cycles per byte here); with one
 * thread the two passes took 0.18 s of the 0.58 s inverse of a 64 MiB column (inv_bench, lanes/M.md). Now tiles =
 * SUB x threads and task id walks its SUB = 4 consecutive tiles together, one byte of each per step, each tile with
 * its own counters (bins[]), so four independent increments are in flight. The tiles' counters are combined in tile
 * order exactly as before (b4_inverse()), so the ranks, the links and the output bytes are the same. (Counting with
 * several tables to break this dependency is folklore; zstd's histogram code is publicly known to use four tables.
 * This code follows the idea, not that source.) */
enum { SUB=4 };
static void histogram(void *ctx,int id,int worker) {
    (void)worker;
    Jobs *j=ctx;
    const uint8_t *s[SUB];
    uint32_t *h[SUB];
    int len[SUB],m=INT32_MAX;
    for(int q=0;q<SUB;q++) {
        int t=id*SUB+q,lo=(int)((int64_t)j->n*t/j->tiles),hi=(int)((int64_t)j->n*(t+1)/j->tiles);
        s[q]=j->src+lo; len[q]=hi-lo; h[q]=j->bins[t];
        if(len[q]<m) m=len[q];
    }
    for(int i=0;i<m;i++) { h[0][s[0][i]]++; h[1][s[1][i]]++; h[2][s[2][i]]++; h[3][s[3][i]]++; }
    for(int q=0;q<SUB;q++) for(int i=m;i<len[q];i++) h[q][s[q][i]]++;
}
static void links(void *ctx,int id,int worker) {
    (void)worker;
    Jobs *j=ctx;
    int lo[SUB],len[SUB],m=INT32_MAX;
    uint32_t *h[SUB],p=(uint32_t)j->rows[0],wide=(uint32_t)j->wide;
    for(int q=0;q<SUB;q++) {
        int t=id*SUB+q,hi=(int)((int64_t)j->n*(t+1)/j->tiles);
        lo[q]=(int)((int64_t)j->n*t/j->tiles); len[q]=hi-lo[q]; h[q]=j->bins[t];
        if(len[q]<m) m=len[q];
    }
    /* row of column byte i: i, or i+1 from the primary row on; link: rank+1 (wide) or rank<<8|c (as before) */
#define LINK(q,i) do { uint32_t x=(uint32_t)(lo[q]+(i)),c=j->src[x],rank=h[q][c]++; \
        j->map[x+(x>=p)]=wide?rank+1:(rank<<8)|c; } while(0)
    for(int i=0;i<m;i++) { LINK(0,i); LINK(1,i); LINK(2,i); LINK(3,i); }
    for(int q=0;q<SUB;q++) for(int i=m;i<len[q];i++) LINK(q,i);
#undef LINK
}
/* CLAUDE 2026-12-18 (lane M) M1: COMPACT LINKS for long columns (n > INV_COMPACT_MIN = 32 MiB; inverse.h).
 *
 * Why: the 32-bit links above need 4(n+1) bytes beside the n-byte output, about 5n in all: a 64 MiB block decoded
 * in 333-338 MiB against codec 18's 275-303 MiB (lanes/R3-verify.md, major finding 1).
 *
 * What: the rows 0..n+1 are cut into blocks of 2^INV_K rows. Row i (not the primary row) holds its byte c = L[i]
 * and its LOCAL rank: the number of rows before i IN ITS BLOCK whose byte is also c. One table, chk, holds for every
 * block b and byte c the next row of the block's first c:
 *     chk[b][c] = 1 + starts[c] + (number of rows before row b*2^INV_K, primary excluded, whose byte is c),
 * so the row that follows row i in the walk (the "+1" counts row 0, the row of the empty suffix, as before) is
 *     LF(i) + 1 = chk[i >> INV_K][c] + local(i),
 * the same value the 32-bit links hold (v>>8 plus the high bits, or rank+1 in wide mode); the output bytes are the
 * same. An entry is local << 8 | c, INV_W = INV_K + 8 bits, packed back to back (entry i at bit INV_W*i, little-
 * endian); chk sits before the entries in the scratch. Size (b4_inverse_scratch()): 1 KiB per block plus
 * INV_W(n+2)/8 bytes: with INV_K = 16 (INV_W = 24), 3n + n/64 = 3.02n instead of 4(n+1); for one 64 MiB block
 * 193 MiB instead of 256. (INV_K = 14, 22-bit entries, would give 2.81n, but its 4 MiB chk misses the cache on the
 * walk: +42% inverse time at one thread, INV_K = 12 +78%; lanes/M.md.)
 *
 * Literature: this is a rank directory, the textbook way to answer rank queries in small space: a sampled table of
 * absolute counts per block plus a short count inside the block (Jacobson, "Space-efficient static trees and graphs",
 * FOCS 1989; for the BWT, Ferragina and Manzini, "Opportunistic data structures with applications", FOCS 2000, whose
 * occurrence counts per bucket play the role of chk). Here the in-block count is not computed by a scan: it is
 * stored, precomputed, beside the byte, so a step of the walk costs one load of the entry and one load of chk
 * (1 KiB per 2^16 rows: 1 MiB for 64 MiB, which stays in the L2 cache), as the 32-bit links' narrow mode costs one
 * load of the link and one of starts[]. The other routes are measured in lanes/M.md.
 *
 * The primary row (never visited by a valid chain) gets the entry 0 (byte 0, local 0), and one extra row n+1 the
 * entry 0 as well: every entry then gives a next row of at most n+1 (chk[b][c] <= 1 + n), so a chain of a damaged
 * frame stays inside the table; it fails its end check (or the frame's CRC), as before. Was (32-bit links): the
 * primary row held row 0's link; a damaged frame's chain may now walk different rows than before, and still fails.
 * Everything here is integer arithmetic, the same on every CPU and thread count (the blocks are cut by row number,
 * not by thread). */
#ifndef INV_KBITS
#define INV_KBITS 16
#endif
enum { INV_K=INV_KBITS, INV_W=INV_K+8 };
#define INV_EMASK ((1u<<INV_W)-1u)
static inline uint32_t inv_ld32(const uint8_t *p) {
    uint32_t x;
    memcpy(&x,p,4);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_BIG_ENDIAN__
    x=__builtin_bswap32(x);
#endif
    return x;
}
static inline void inv_st32(uint8_t *p,uint32_t x) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_BIG_ENDIAN__
    x=__builtin_bswap32(x);
#endif
    memcpy(p,&x,4);
}
/* entry of row i: INV_W bits at bit INV_W*i (INV_W + 7 <= 32, so one 4-byte load holds it) */
static inline uint32_t inv_entry(const uint8_t *pk,uint32_t row) {
    uint64_t bit=(uint64_t)row*INV_W;
    return (inv_ld32(pk+(bit>>3))>>(bit&7))&INV_EMASK;
}
static size_t inv_chk_bytes(int n) { return (size_t)((((uint32_t)n+1)>>INV_K)+1)*256*sizeof(uint32_t); }
size_t b4_inverse_scratch(int n) {
    if(n<=0) return 4;
    if(n<=INV_COMPACT_MIN) return 4*((size_t)n+1);
    /* chk, then the entries of rows 0..n+1, then 8 bytes so that the 4-byte load of the last entry stays inside */
    return inv_chk_bytes(n)+(((size_t)n+2)*INV_W+7)/8+8;
}
/* the number of column bytes before row r: rows before the primary row p hold column bytes 0..p-1, the primary row
 * holds none, and every row after it holds the column byte r-1 */
static inline uint32_t inv_col(uint32_t r,uint32_t p) { return r-(r>p); }
/* M3 for the compact links: the counting and the entries of four PLAIN blocks (2^INV_K rows, none of them the
 * primary row or the extra row, so 2^INV_K column bytes) are done together, one byte of each per step, with four
 * counter tables (see histogram() above for why); the other blocks (at most two: the primary row's and the last) one
 * at a time. Same counts, same entries. */
static inline int inv_plain(const Jobs *j,int b) {
    uint32_t r0=(uint32_t)b<<INV_K,r1=r0+(1u<<INV_K),p=(uint32_t)j->rows[0];
    return r1<=(uint32_t)j->n+1 && !(p>=r0 && p<r1);
}
static inline int inv_plain4(const Jobs *j,int b,int b1) {
    return b+3<b1 && inv_plain(j,b) && inv_plain(j,b+1) && inv_plain(j,b+2) && inv_plain(j,b+3);
}
static void hist_c(void *ctx,int id,int worker) {
    (void)worker;
    Jobs *j=ctx;
    uint32_t p=(uint32_t)j->rows[0],end=(uint32_t)j->n+1; /* rows 0..n hold the column; row n+1 is the extra row */
    int b0=(int)((int64_t)j->nblk*id/j->ptiles),b1=(int)((int64_t)j->nblk*(id+1)/j->ptiles);
    for(int b=b0;b<b1;b++) {
        if(inv_plain4(j,b,b1)) {
            uint32_t *h0=j->chk+(size_t)b*256,*h1=h0+256,*h2=h0+512,*h3=h0+768;
            const uint8_t *s0=j->src+inv_col((uint32_t)b<<INV_K,p),*s1=s0+(1u<<INV_K),*s2=s1+(1u<<INV_K),*s3=s2+(1u<<INV_K);
            memset(h0,0,4*256*sizeof *h0);
            for(uint32_t i=0;i<1u<<INV_K;i++) { h0[s0[i]]++; h1[s1[i]]++; h2[s2[i]]++; h3[s3[i]]++; }
            b+=3;
            continue;
        }
        uint32_t *h=j->chk+(size_t)b*256;
        uint32_t r0=(uint32_t)b<<INV_K,r1=r0+(1u<<INV_K);
        if(r1>end) r1=end;
        memset(h,0,256*sizeof *h);
        if(r0>=r1) continue;
        const uint8_t *s=j->src+inv_col(r0,p),*e=j->src+inv_col(r1,p);
        for(;s<e;s++) h[*s]++;
    }
}
/* entries of whole blocks: a 64-bit bit buffer, stored 32 bits at a time; a block starts at a multiple of 32 bits
 * (2^INV_K * INV_W bits, INV_K >= 5), so the tasks write disjoint bytes. */
static void fill_c(void *ctx,int id,int worker) {
    (void)worker;
    Jobs *j=ctx;
    uint32_t p=(uint32_t)j->rows[0],x=(uint32_t)j->n+1; /* x = the extra row */
    int b0=(int)((int64_t)j->nblk*id/j->ptiles),b1=(int)((int64_t)j->nblk*(id+1)/j->ptiles);
    for(int b=b0;b<b1;b++) {
#if INV_KBITS==16 /* INV_W == 24 (INV_W is an enum, not visible to #if) */
        if(inv_plain4(j,b,b1)) {
            /* four plain blocks together; 4 entries of 24 bits = three 32-bit words per block and step */
            uint32_t L[4][256];
            const uint8_t *s[4];
            uint8_t *o[4];
            memset(L,0,sizeof L);
            for(int q=0;q<4;q++) {
                uint32_t r0=(uint32_t)(b+q)<<INV_K;
                s[q]=j->src+inv_col(r0,p); o[q]=j->pk+(size_t)r0*3;
            }
            for(uint32_t i=0;i<1u<<INV_K;i+=4) {
                uint32_t e[4][4];
                for(int k=0;k<4;k++)
                    for(int q=0;q<4;q++) { uint32_t c=s[q][i+k]; e[q][k]=L[q][c]++<<8|c; }
                for(int q=0;q<4;q++) {
                    inv_st32(o[q],e[q][0]|e[q][1]<<24); inv_st32(o[q]+4,e[q][1]>>8|e[q][2]<<16);
                    inv_st32(o[q]+8,e[q][2]>>16|e[q][3]<<8);
                    o[q]+=12;
                }
            }
            b+=3;
            continue;
        }
#endif
        uint32_t loc[256];
        memset(loc,0,sizeof loc);
        uint32_t r0=(uint32_t)b<<INV_K,r1=r0+(1u<<INV_K);
        if(r1>x+1) r1=x+1;
        uint8_t *o=j->pk+(((uint64_t)r0*INV_W)>>3);
        uint64_t acc=0;
        int nb=0;
        const uint8_t *s=j->src+inv_col(r0,p);
        for(uint32_t r=r0;r<r1;r++) {
            uint32_t e=0;
            if(r!=p && r!=x) { uint32_t c=*s++; e=loc[c]++<<8|c; }
            acc|=(uint64_t)e<<nb;
            nb+=INV_W;
            if(nb>=32) { inv_st32(o,(uint32_t)acc); o+=4; acc>>=32; nb-=32; }
        }
        for(;nb>0;nb-=8,acc>>=8) *o++=(uint8_t)acc;
        if(b==j->nblk-1) memset(o,0,8);
    }
}
static inline uint32_t visit(const Jobs *j,uint32_t row,uint8_t *out,int mode) {
    if(mode==3) {
        /* CLAUDE 2026-12-18 (lane M) M1: compact links (above): next row = chk[block][c] + local */
        uint32_t e=inv_entry(j->pk,row);
        *out=(uint8_t)e;
        return j->chk[(row>>INV_K)<<8|(e&255)]+(e>>8);
    }
    uint32_t v=j->map[row],c=(uint8_t)v;
    if(mode==2) {
        /* CLAUDE 2026-12-18 (lane K) K3: the byte of this row is the one whose range of LF values holds v-1 = LF(row)
         * (links() gives every row of byte c an LF value in [starts[c], starts[c]+count[c])): the largest c with
         * starts[c] <= v-1, found from tbl and, when a 2^sh-row cell holds a range boundary, a binary search between
         * the bytes at the cell's two ends. Was *out = src[row - (row >= rows[0])], a read of the column, which forced
         * b4_inverse() to copy the column (n bytes) when it inverts in place (src == out). The chain itself (v) is
         * unchanged, and the byte is off its critical path. The primary row (never visited by a valid chain; its
         * map entry is a copy of row 0's) gives the byte of the row before it, as the old column read did. */
        uint32_t r=(row==(uint32_t)j->rows[0]?j->map[row-1]:v)-1,k=r>>j->sh;
        int lo=j->tbl[k],hi=j->tbl[k+1];
        while(lo<hi) { int mid=(lo+hi+1)>>1; if(j->starts[mid]<=r) lo=mid; else hi=mid-1; }
        *out=(uint8_t)lo;
        return v;
    }
    *out=(uint8_t)c;
    if(!mode) return (v>>8)+1;
    uint32_t first=j->starts[c];
    return first+(((v>>8)-first)&(MOD-1))+1;
}
/* CLAUDE 2026-12-17 (lane C): the chain walk is rewritten so that all sampled rows are walked interleaved, also
 * with one thread. Codex's group() took LANES=4 chains per task and only interleaved a task that had exactly
 * four; the P4B1 frame passed one row per block, so every block was one dependent chain (one cache miss after
 * another: 44-75 cycles per byte at 4 MiB and 250-290 at 32 MiB in the p4b probe, understand/p4b.md 3.8).
 * Lane C's P4J1 frame stores R = 8 or 16 rows per block (frame.c, FORMAT.md); chains() walks up to MAX_LANES = 16
 * chains of one task in lockstep, so 8 or 16 independent loads are in flight. Published background: the inverse
 * BWT is a chain of dependent random accesses, and starting several chains at sampled positions to overlap their
 * cache misses is the standard remedy (Karkkainen, Kempa and Puglisi, "Slashing the time for BWT inversion",
 * DCC 2012, "multi-start" inversion; native-perf-20261217/understand/LITERATURE-PERF.md section 4).
 *
 * Tasks: chains are split into contiguous groups of at most MAX_LANES; with T threads there are at least T tasks
 * when there are at least T chains, so threads still share a block. The output does not depend on the split:
 * every chain writes its own disjoint range out[k*step .. end_k), and the check at the end of each chain
 * (row == rows[k]) is the same as Codex's.
 *
 * Unequal chains (the last chain of a block is shorter when step does not divide n; Codex's frame passed a step
 * larger than n): the lanes are walked in rounds; each round advances every live lane by the shortest remaining
 * length, then retires the finished lanes (checking their rows) and continues with the rest. With P4J1's
 * step = ceil(n/R) the last chain is at most R-1 bytes shorter, so practically all bytes go through the full
 * round. run_lanes() is always inlined with a literal lane count (16, 8, 4) so the inner loop is unrolled. */
#define INV_INLINE static inline __attribute__((always_inline))
INV_INLINE void run_lanes(const Jobs *j,uint32_t *row,uint8_t **ptr,const int lanes,size_t common,const int mode) {
    for(size_t t=0;t<common;t++)
        for(int i=0;i<lanes;i++) row[i]=visit(j,row[i],--ptr[i],mode);
}
INV_INLINE void chains(Jobs *j,int first,int last,int worker,const int mode) {
    uint32_t row[MAX_LANES];
    uint8_t *ptr[MAX_LANES],*lo[MAX_LANES];
    int id[MAX_LANES],lanes=0;
    for(int k=first;k<last;k++) {
        size_t end=k+1==j->count?(size_t)j->n:(size_t)(k+1)*(size_t)j->step;
        row[lanes]=k+1==j->count?0u:(uint32_t)j->rows[k+1];
        ptr[lanes]=j->out+end;
        lo[lanes]=j->out+(size_t)k*(size_t)j->step;
        id[lanes++]=k;
    }
    while(lanes) {
        size_t common=SIZE_MAX;
        for(int i=0;i<lanes;i++) if((size_t)(ptr[i]-lo[i])<common) common=(size_t)(ptr[i]-lo[i]);
        switch(lanes) {
            case 16: run_lanes(j,row,ptr,16,common,mode); break;
            case 8: run_lanes(j,row,ptr,8,common,mode); break;
            case 4: run_lanes(j,row,ptr,4,common,mode); break;
            default:
                for(size_t t=0;t<common;t++)
                    for(int i=0;i<lanes;i++) row[i]=visit(j,row[i],--ptr[i],mode);
        }
        int keep=0;
        for(int i=0;i<lanes;i++) {
            if(ptr[i]==lo[i]) {
                if(row[i]!=(uint32_t)j->rows[id[i]]) j->bad[worker]=1;
                continue;
            }
            row[keep]=row[i]; ptr[keep]=ptr[i]; lo[keep]=lo[i]; id[keep]=id[i]; keep++;
        }
        lanes=keep;
    }
}
static void walk(void *ctx,int id,int worker) {
    Jobs *j=ctx;
    /* chains of task id: a contiguous share of 0..count-1, at most MAX_LANES of them (see b4_inverse) */
    int first=(int)((int64_t)j->count*id/j->tasks),last=(int)((int64_t)j->count*(id+1)/j->tasks);
    if(j->pk) chains(j,first,last,worker,3); /* CLAUDE 2026-12-18 (lane M) M1: compact links */
    else if(j->wide) chains(j,first,last,worker,2);
    else if(j->n>MOD) chains(j,first,last,worker,1);
    else chains(j,first,last,worker,0);
}
/* CLAUDE 2026-12-18 (lane M) M2: THE WALK ON SEVERAL THREADS, BY A RULING SET (list ranking).
 *
 * Why: the walk above has one chain per sampled row, R = 16 for a block of 16 MiB or more (frame.c j_rows()). Each
 * chain is a sequence of dependent cache misses, so the walk's time is (longest chain) x (latency of one step),
 * whatever the thread count: a 64 MiB block walked in 0.455 s on one thread and 0.428 s on four (inv_bench,
 * lanes/M.md), and with 64 sampled rows (a frame we do not write) it took 0.13 s on four. More chains need more rows
 * of known text position, which the frame does not store (the encoder does not change in this lane).
 *
 * How: the inverse permutation is a linked list, and the walk is list ranking. A ruling set (Reid-Miller, "List
 * ranking and list scan on the Cray C-90", SPAA 1994; also Sibeyn, "Ultimate parallel list ranking?", HiPC 1999;
 * JaJa, "An Introduction to Parallel Algorithms", Addison-Wesley 1992, chapter 3, list ranking) cuts the list at
 * chosen nodes, the rulers; each
 * ruler walks its piece of the list until it reaches the next ruler, recording the length; a short sequential pass
 * then gives every ruler its rank (here: its text position), and every piece is moved to its place. Here the rulers
 * are the frame's sampled rows (positions known), row 0 (position n) and M more rows spread evenly over 1..n
 * (positions unknown); a ruler's piece ends at the first ruler or primary row it reaches. Every row is visited once,
 * as in the walk above; the pieces are walked by threads x MAX_LANES lanes in lockstep (the same interleaving as
 * chains()), each lane taking the next piece when its piece ends.
 *
 * Where the bytes go before their position is known: into the output buffer itself, which holds nothing else during
 * the walk (the walk never reads the column: modes 0, 1 and 3 hold the byte in the link, mode 2 derives it), in
 * chunks of RULE_C bytes taken from a shared counter, filled downwards (so a piece's bytes lie in ascending text
 * order); a small extra pool of (lanes + 1) chunks takes the space lost in the last chunk of each lane. After the
 * walk the links are dead: the output buffer is copied into the scratch, and every piece is copied from there to its
 * text position. Extra memory (b4_inverse_heap()): the pool, the table of pieces and the rulers, about 1.2 MiB for
 * a 64 MiB block at four threads; no second copy of anything n-sized.
 *
 * Same bytes, same verdict as the walk above: the result is accepted only if the pieces form ONE path from row 0
 * (position n) to the primary row (position 0) through every ruler, of total length n, that reaches each sampled
 * row rows[k] at position k*step. That is exactly what the chains above check (chain k from rows[k+1] ends on rows[k]
 * after its length), and the bytes are the same LF walk. In every other case (a damaged frame, a pool or table that
 * runs out, a ruler cycle) the walk above is run on the same links, so the inverse returns what it returned before,
 * whatever the thread count. The stop test of each step (is this row a ruler?) is a 1-bit filter in L1 (32 KiB for
 * 4096 rulers) and, on a hit, an open-addressing hash table; neither is on the chain's critical path. */
#ifdef P4J_TEST_SCALE
enum { RULE_C=256, RULE_MIN=1<<12, INV_THREAD_MIN=1<<10 };
#else
enum { RULE_C=1<<14, RULE_MIN=1<<20, INV_THREAD_MIN=1<<16 };
#endif
enum { RULE_ROWS=64 }; /* the P4J frame stores at most 16 rows per block; P4B1 one */
typedef struct { uint32_t start,end,len; } RSub;
typedef struct { uint8_t *lo; uint32_t sub,t0,len; } RPiece;
typedef struct {
    int nsub,maxpiece,lanes;
    uint32_t hmask,fshift;
    uint32_t *hkey; int32_t *hval;      /* start row -> piece id (-1: the primary row, end of the list) */
    uint32_t *filt;                      /* 1-bit filter of the stop rows */
    RSub *sub; RPiece *piece; uint32_t *pos;
    uint8_t *extra,*out,*scr;
    size_t n,nco,nchunk;
    _Atomic int next_sub,npiece,abort;
    _Atomic size_t next_chunk;
} Rule;
static inline uint32_t rhash(uint32_t row) { return row*0x9E3779B1u; }
static inline uint32_t rfilt(const Rule *R,uint32_t row) { uint32_t h=rhash(row)>>R->fshift; return (R->filt[h>>5]>>(h&31))&1u; }
static int32_t rlook(const Rule *R,uint32_t row) { /* -2: not a stop row */
    for(uint32_t h=rhash(row)&R->hmask;;h=(h+1)&R->hmask) {
        if(R->hkey[h]==row) return R->hval[h];
        if(R->hkey[h]==UINT32_MAX) return -2;
    }
}
static int rput(Rule *R,uint32_t row,int32_t id) { /* 0 if row was already there */
    uint32_t h=rhash(row)&R->hmask;
    for(;R->hkey[h]!=UINT32_MAX;h=(h+1)&R->hmask) if(R->hkey[h]==row) return 0;
    R->hkey[h]=row; R->hval[h]=id;
    uint32_t f=rhash(row)>>R->fshift;
    R->filt[f>>5]|=1u<<(f&31);
    return 1;
}
/* sizes of the ruling set for n bytes and `threads` threads: lanes, rulers M, pieces, chunks, filter and hash bits */
typedef struct { int lanes,nsub,maxpiece,fbits,hbits; size_t nco,nchunk,bytes; } RSize;
static RSize rule_size(int n,int threads,int count) {
    RSize s;
    s.lanes=threads*MAX_LANES;
    int m=n>>14;
    if(m<4*s.lanes) m=4*s.lanes;
    if(m>1<<16) m=1<<16;
    if(m>n) m=n;
    s.nsub=1+count+m; /* row 0, rows[1..count-1], the rulers; +1 spare */
    s.nco=((size_t)n+RULE_C-1)/RULE_C;
    s.nchunk=s.nco+(size_t)s.lanes+1;
    s.maxpiece=(int)s.nchunk+s.nsub+1;
    s.fbits=12; while(s.fbits<22 && (1<<s.fbits)<64*(s.nsub+1)) s.fbits++;
    s.hbits=4; while((1<<s.hbits)<4*(s.nsub+1)) s.hbits++;
    s.bytes=((size_t)s.lanes+1)*RULE_C+((size_t)1<<s.fbits)/8+((size_t)8<<s.hbits)+(size_t)s.nsub*(sizeof(RSub)+4)+
            (size_t)s.maxpiece*sizeof(RPiece)+64;
    return s;
}
/* CLAUDE 2026-12-19 (lane S): sizes of the one-thread multi-start walk (mask_walk() below, "THE WALK ON ONE THREAD,
 * FROM MORE STARTS"): one ruler per 2^s rows, s = floor(log2 n) - MW_OFF clamped to MW_SMIN..MW_SMAX (4,096 to 8,191
 * pieces of about 2^s rows each up to 16 MiB; 4,096 rows per piece above); MW_LANES lanes; chunks of MW_C bytes (NOT
 * a multiple of 16 KiB: see mask_walk()). The test-scale build (P4J_TEST_SCALE) uses small chunks and a low MW_MIN so
 * that the tests reach this walk, its chunk changes and its pool with small inputs. */
#ifdef P4J_TEST_SCALE
enum { MW_C=256+64, MW_MIN=1<<12, MW_SMIN=2 };
#else
enum { MW_C=(1<<14)+128, MW_MIN=1<<21, MW_SMIN=6 };
#endif
/* MW_OFF, MW_SMAX, MW_LANES: chosen by inv_bench on webster prefixes of 1.5 to 33 MB (lanes/S.md); any values
 * give the same bytes */
#ifndef MW_OFF
#define MW_OFF 12
#endif
#ifndef MW_SMAX
#define MW_SMAX 12
#endif
#ifndef MW_LANES
#define MW_LANES 32
#endif
/* CLAUDE 2026-12-19 (lane S): MFrag, MSize, mw_size(): a fragment of a piece in a chunk, and the walk's sizes.
 * CLAUDE 2026-12-23 (lane SF): the check walks no longer take chunks (their bytes go to one sink chunk, see
 * mask_walk()), so the pool is MW_LANES + 2 chunks plus the sink, whatever the row count (was MW_LANES + 2 + nv
 * chunks, sized in b4_inverse_heap() for 64 rows: up to 1.0 MiB of pool), and fragments are recorded for the ruler
 * pieces only (maxfrag = nchunk + np + 1 plus the rooms of mw_steal(), see mw_size(); was nchunk + nsub + 1). */
/* CLAUDE 2026-12-23 (lane SF): MFrag.at = where the fragment's bytes lie: an offset into the output buffer (< n) or,
 * from n on, into the pool (was a pointer: 24 bytes per fragment with padding, now 16) */
typedef struct { uint32_t at,sub,t0,len; } MFrag;
typedef struct { int s,np,nv,nsub,maxfrag; size_t nco,nchunk,bytes; } MSize;
/* CLAUDE 2026-12-24 (lane U): mw_size2(n, count, pair): the same sizes; with pair = 1 (the pair walk, "THE PAIR WALK"
 * below) the pool has ceil((np + 1) / MW_C) chunks more, because every pair step takes two bytes of room and a piece
 * that ends with a single step leaves one byte of its room unused (at most one per piece, np pieces), and the last
 * chunk of the output buffer loses one byte when n is odd (rooms must have an even size). pair = 0 gives exactly
 * lane SF's figures (mw_size() below), so b4_inverse_heap() and the frame's bound are unchanged. */
static MSize mw_size2(int n,int count,int pair);
static MSize mw_size(int n,int count) { return mw_size2(n,count,0); }
static MSize mw_size2(int n,int count,int pair) {
    MSize z;
    int b=0;
    while(b<30 && ((uint32_t)n>>(b+1))) b++; /* floor(log2 n) */
    z.s=b-MW_OFF<MW_SMIN?MW_SMIN:b-MW_OFF>MW_SMAX?MW_SMAX:b-MW_OFF;
    z.np=(int)((uint32_t)n>>z.s)+2;          /* slot m < np-1: the ruler in rows m << s .. (m+1) << s; np-1: row 0 */
    z.nv=count-1;                             /* one check walk per sampled row rows[1..count-1] */
    z.nsub=z.np+z.nv;
    z.nco=((size_t)n+MW_C-1)/MW_C;
    /* CLAUDE 2026-12-23 (lane SF): the output buffer's chunks, then a pool of MW_LANES + 2 (was + nv more); the
     * ruler pieces of a valid frame never need more than MW_LANES of it (mask_walk(), "Pool") */
    z.nchunk=z.nco+MW_LANES+2;
    if(pair) z.nchunk+=((size_t)z.np+1+MW_C-1)/MW_C; /* CLAUDE 2026-12-24 (lane U): see mw_size2() above */
    /* CLAUDE 2026-12-23 (lane SF): was nchunk + nsub + 1. A fragment ends at a piece's end (np) or where its room is
     * full: a chunk (nchunk) or a room from mw_steal() (only once the output buffer's chunks are all taken: less than
     * MW_LANES chunks' room is then free in the lanes' rooms, plus the pool's MW_LANES + 2, and every room it hands
     * out is a disjoint part of that, at least MW_C / 32: at most 32 (2 MW_LANES + 2) of them). Too few would only
     * send the block to the chains (mw_frag() sets abort). */
    z.maxfrag=(int)z.nchunk+z.np+1+32*(2*MW_LANES+2);
    /* CLAUDE 2026-12-23 (lane SF): + MW_C for the check walks' sink */
    z.bytes=(z.nchunk-z.nco+1)*MW_C+(size_t)z.nsub*3*sizeof(uint32_t)+(size_t)z.np*sizeof(uint32_t)+
            (size_t)z.maxfrag*sizeof(MFrag)+64;
    return z;
}
size_t b4_inverse_heap(int n,int threads) {
    if(threads>MAX_TEAM) threads=MAX_TEAM;
    /* CLAUDE 2026-12-19 (lane S): one thread: the multi-start walk's pool and tables (mask_walk(), at most RULE_ROWS
     * sampled rows); was 0 */
    /* CLAUDE 2026-12-23 (lane SF): the row count now changes mw_size() by 12 bytes per row only (the pieces' start,
     * end and length), so sizing it for RULE_ROWS = 64 rows costs 576 bytes more than for a frame's 16; the pool
     * itself no longer depends on it. The P4J frame's own bound (frame.c j_decode_bound()) takes the larger of this
     * at one thread and at the frame's thread count, because a block's inverse may get either. */
    if(threads<2) return n>=MW_MIN?mw_size(n,RULE_ROWS).bytes:0;
    if(n<RULE_MIN) return 0;
    return rule_size(n,threads,RULE_ROWS).bytes; /* rule_walk() runs only with at most RULE_ROWS sampled rows */
}
static int rule_chunk(Rule *R,uint8_t **lo,uint8_t **hi) {
    size_t q=atomic_fetch_add_explicit(&R->next_chunk,1,memory_order_relaxed);
    if(q>=R->nchunk) { atomic_store_explicit(&R->abort,1,memory_order_relaxed); return 0; }
    if(q<R->nco) { *lo=R->out+q*RULE_C; *hi=q+1==R->nco?R->out+R->n:*lo+RULE_C; }
    else { *lo=R->extra+(q-R->nco)*RULE_C; *hi=*lo+RULE_C; }
    return 1;
}
static void rule_piece(Rule *R,uint8_t *lo,int sub,uint32_t t0,uint32_t len) {
    if(!len) return;
    int k=atomic_fetch_add_explicit(&R->npiece,1,memory_order_relaxed);
    if(k>=R->maxpiece) { atomic_store_explicit(&R->abort,1,memory_order_relaxed); return; }
    R->piece[k]=(RPiece){lo,(uint32_t)sub,t0,len};
}
/* steps of `lanes` lanes in lockstep until a chunk is full or a lane's row passes the filter (after that round) */
INV_INLINE size_t rule_steps(const Jobs *j,const Rule *R,uint32_t *row,uint8_t **ptr,const int lanes,size_t common,
                             const int mode) {
    size_t t=0;
    while(t<common) {
        uint32_t hit=0;
        for(int i=0;i<lanes;i++) { row[i]=visit(j,row[i],--ptr[i],mode); hit|=rfilt(R,row[i]); }
        t++;
        if(hit) break;
    }
    return t;
}
INV_INLINE void rule_run(Jobs *j,Rule *R,const int mode) {
    uint32_t row[MAX_LANES],t0[MAX_LANES];
    uint8_t *ptr[MAX_LANES],*lo[MAX_LANES],*ph[MAX_LANES];
    int sid[MAX_LANES],lanes=0;
    while(lanes<MAX_LANES) {
        int s=atomic_fetch_add_explicit(&R->next_sub,1,memory_order_relaxed);
        if(s>=R->nsub) break;
        uint8_t *hi;
        if(!rule_chunk(R,&lo[lanes],&hi)) return;
        row[lanes]=R->sub[s].start; sid[lanes]=s; t0[lanes]=0; ptr[lanes]=ph[lanes]=hi;
        lanes++;
    }
    while(lanes && !atomic_load_explicit(&R->abort,memory_order_relaxed)) {
        size_t common=SIZE_MAX;
        for(int i=0;i<lanes;i++) if((size_t)(ptr[i]-lo[i])<common) common=(size_t)(ptr[i]-lo[i]);
        switch(lanes) {
            case 16: rule_steps(j,R,row,ptr,16,common,mode); break;
            case 8: rule_steps(j,R,row,ptr,8,common,mode); break;
            default: {
                size_t t=0;
                while(t<common) {
                    uint32_t hit=0;
                    for(int i=0;i<lanes;i++) { row[i]=visit(j,row[i],--ptr[i],mode); hit|=rfilt(R,row[i]); }
                    t++;
                    if(hit) break;
                }
            }
        }
        int keep=0;
        for(int i=0;i<lanes;i++) {
            int live=1;
            if(rfilt(R,row[i]) && rlook(R,row[i])!=-2) { /* the piece ends: row[i] is a ruler or the primary row */
                uint32_t len=(uint32_t)(ph[i]-ptr[i]);
                rule_piece(R,ptr[i],sid[i],t0[i],len);
                R->sub[sid[i]].end=row[i]; R->sub[sid[i]].len=t0[i]+len;
                int s=atomic_fetch_add_explicit(&R->next_sub,1,memory_order_relaxed);
                if(s>=R->nsub) live=0;
                else { row[i]=R->sub[s].start; sid[i]=s; t0[i]=0; ph[i]=ptr[i]; }
            }
            if(live && ptr[i]==lo[i]) { /* the chunk is full: the piece goes on in a new chunk */
                uint32_t len=(uint32_t)(ph[i]-ptr[i]);
                rule_piece(R,ptr[i],sid[i],t0[i],len);
                t0[i]+=len;
                uint8_t *hi;
                if(!rule_chunk(R,&lo[i],&hi)) return;
                ptr[i]=ph[i]=hi;
            }
            if(!live) continue;
            row[keep]=row[i]; t0[keep]=t0[i]; ptr[keep]=ptr[i]; lo[keep]=lo[i]; ph[keep]=ph[i]; sid[keep]=sid[i];
            keep++;
        }
        lanes=keep;
    }
}
typedef struct { Jobs *j; Rule *R; } RCtx;
static void rule_task(void *ctx,int id,int worker) {
    (void)id; (void)worker;
    RCtx *c=ctx;
    if(c->j->pk) rule_run(c->j,c->R,3);
    else if(c->j->wide) rule_run(c->j,c->R,2);
    else if(c->j->n>MOD) rule_run(c->j,c->R,1);
    else rule_run(c->j,c->R,0);
}
static void rule_save(void *ctx,int id,int worker) { /* the output buffer (the pieces) into the dead links */
    (void)worker;
    RCtx *c=ctx;
    size_t n=c->R->n,lo=n*(size_t)id/(size_t)c->j->tiles,hi=n*(size_t)(id+1)/(size_t)c->j->tiles;
    memcpy(c->R->scr+lo,c->R->out+lo,hi-lo);
}
static void rule_place(void *ctx,int id,int worker) { /* every piece to its text position */
    (void)worker;
    RCtx *c=ctx;
    Rule *R=c->R;
    int np=atomic_load(&R->npiece),k0=(int)((int64_t)np*id/c->j->tiles),k1=(int)((int64_t)np*(id+1)/c->j->tiles);
    for(int k=k0;k<k1;k++) {
        const RPiece *p=R->piece+k;
        const uint8_t *from=p->lo>=R->out && p->lo<R->out+R->n?R->scr+(p->lo-R->out):p->lo;
        memcpy(R->out+(R->pos[p->sub]-p->t0-p->len),from,p->len);
    }
}
/* the ruling-set walk; 1 if it inverted the block, 0 if the caller must run the chains (walk()) instead */
static int rule_walk(Jobs *j,int threads) {
    RSize s=rule_size(j->n,threads,j->count);
    uint8_t *mem=malloc(s.bytes);
    if(!mem) return 0;
    Rule R;
    memset(&R,0,sizeof R);
    uint8_t *m=mem;
    R.extra=m; m+=((size_t)s.lanes+1)*RULE_C;
    R.filt=(uint32_t *)(void *)m; m+=((size_t)1<<s.fbits)/8;
    R.hkey=(uint32_t *)(void *)m; m+=(size_t)4<<s.hbits;
    R.hval=(int32_t *)(void *)m; m+=(size_t)4<<s.hbits;
    R.sub=(RSub *)(void *)m; m+=(size_t)s.nsub*sizeof(RSub);
    R.pos=(uint32_t *)(void *)m; m+=(size_t)s.nsub*4;
    R.piece=(RPiece *)(void *)(((uintptr_t)m+15)&~(uintptr_t)15);
    memset(R.filt,0,((size_t)1<<s.fbits)/8);
    memset(R.hkey,0xff,(size_t)4<<s.hbits);
    R.fshift=32u-(uint32_t)s.fbits; R.hmask=(1u<<s.hbits)-1u;
    R.maxpiece=s.maxpiece; R.lanes=s.lanes; R.n=(size_t)j->n; R.nco=s.nco; R.nchunk=s.nchunk;
    R.out=j->out; R.scr=(uint8_t *)j->map;
    /* the rulers: piece 0 starts at row 0 (position n), piece k at rows[k] (position k*step), k = 1..count-1, then
     * up to M rows spread evenly over 1..n that are none of these; the primary row rows[0] ends the list (-1) */
    int ns=0,ok=rput(&R,(uint32_t)j->rows[0],-1);
    R.sub[ns++].start=0; ok&=rput(&R,0,0);
    for(int k=1;k<j->count;k++) { R.sub[ns].start=(uint32_t)j->rows[k]; ok&=rput(&R,(uint32_t)j->rows[k],ns); ns++; }
    int m_rulers=s.nsub-1-j->count;
    for(int i=0;i<m_rulers && ok;i++) {
        uint32_t r=1+(uint32_t)((uint64_t)i*(uint64_t)j->n/(uint64_t)m_rulers);
        if(rlook(&R,r)!=-2) continue;
        R.sub[ns].start=r; rput(&R,r,ns); ns++;
    }
    R.nsub=ns;
    if(!ok) { free(mem); return 0; } /* two equal rows: a damaged frame; the chains decide */
    for(int i=0;i<ns;i++) R.sub[i].len=UINT32_MAX;
    RCtx c={j,&R};
    kolmo_par_for(threads,threads,rule_task,&c);
    int good=!atomic_load(&R.abort);
    /* rank the pieces: from piece 0 (position n) along the ends; one path through all pieces to position 0 */
    if(good) {
        for(int i=0;i<ns;i++) R.pos[i]=UINT32_MAX;
        uint32_t p=(uint32_t)j->n;
        int cur=0,seen=0;
        for(;;) {
            if(cur<0 || cur>=ns || R.pos[cur]!=UINT32_MAX || R.sub[cur].len==UINT32_MAX || R.sub[cur].len>p) { good=0; break; }
            R.pos[cur]=p; seen++;
            p-=R.sub[cur].len;
            int32_t nx=rlook(&R,R.sub[cur].end);
            if(nx==-1) { good=p==0 && seen==ns; break; }
            cur=nx;
        }
        for(int k=1;good && k<j->count;k++) if(R.pos[k]!=(uint32_t)k*(uint32_t)j->step) good=0;
    }
    if(good) {
        j->tiles=threads;
        kolmo_par_for(threads,threads,rule_save,&c);
        kolmo_par_for(threads,threads,rule_place,&c);
    }
    free(mem);
    return good;
}
/* CLAUDE 2026-12-19 (lane S): THE WALK ON ONE THREAD, FROM MORE STARTS (mask_walk()).
 *
 * Why: on one thread the chains above walk R = 8 (columns of 64 KiB to 16 MiB) or 16 (from 16 MiB) chains in lockstep,
 * so at most 8 or 16 cache misses are in flight. Measured on this machine (inv_bench, webster prefixes, one thread,
 * lanes/S.md): with 32 to 48 independent chains the walk of a 33 MB column drops from 29.0 to 20.7 cycles per byte,
 * a 21 MB one from 26.8 to 19.1, a 12 MB one (R = 8) from about 31 to 14.8. The frame cannot store more rows (the
 * bytes must not change), so more chains need starts whose text positions are unknown: lane M's ruling set (above),
 * which runs only on two or more threads. Run on one thread it was SLOWER than the chains (lanes/S.md): its stop test
 * (a hashed 1-bit filter, about 1 false hit per 64 steps of a lane) broke the lockstep loop every few rounds, and its
 * chunks of exactly 16 KiB made every lane write at the same offset modulo 16 KiB, so 16 or 32 write streams fought
 * over the same sets of the 8-way L1 cache.
 *
 * What: the same list ranking (Reid-Miller 1994; JaJa 1992, chapter 3; the sources cited at "THE WALK ON SEVERAL
 * THREADS" above), with rulers that need no table: every row r = primary (mod 2^s) other than the primary row itself,
 * s from mw_size(), plus row 0 (position n), which starts a piece but is never the target of a step (every link value
 * is at least 1). The stop test of a step is then ((r ^ primary) & (2^s - 1)) == 0, which also stops at the primary
 * row: no load and no false hit; the piece that starts at ruler r has the slot r >> s (row 0 the last slot). (A first
 * version used the rulers r = 0 (mod 2^s) and a second compare r == primary: 7% slower walk, lanes/S.md: the walk is
 * bound by how many lanes' steps fit in the core's window, so every instruction per step counts.) MW_LANES = 32 lanes walk the pieces in
 * lockstep, each taking the next piece when its own ends. The bytes go, as in rule_walk(), into chunks of the output
 * buffer (filled downwards), then the pieces are ranked from piece 0 (row 0, position n), the buffer is copied into
 * the dead links and every piece is copied to its text position. The chunk size MW_C = 16 KiB + 128 makes the lanes'
 * write positions differ modulo 16 KiB.
 *
 * Same verdict as the chains: the result is accepted only if the pieces form ONE path from row 0 (position n) to the
 * primary row (position 0) through every ruler, of total length n. Such a path visits n + 1 distinct rows, that is
 * every row 0..n (the extra row n + 1 of compact links is never the target of a step: every link value is at most n),
 * so every sampled row has a position on it. Each sampled row rows[k], k >= 1, is then checked: a short check walk
 * from rows[k] (bytes discarded) to the first ruler or primary row E, of length l, must give pos(E) = k*step - l (a
 * ruler row itself is checked directly: pos = k*step). That holds exactly when rows[k] is the row at text position
 * k*step, which is what the chains check (chain k from rows[k+1] ends on rows[k]); the chain from row 0 ending on the
 * primary row at position 0 is the path's end. In every other case (a damaged frame, a pool or table that runs out, a
 * cycle) the chains are run on the same links, as before, so b4_inverse() returns what it returned before. The walk
 * never reads the column (modes 0, 1 and 3 hold the byte in the link, mode 2 derives it), so it also works in place.
 * A damaged frame cannot make it loop: every step writes one byte into a chunk and the chunks are finite.
 * CLAUDE 2026-12-23 (lane SF): two sentences of the argument made explicit (lanes/S-verify-review.md finding 5).
 * The path's n + 1 rows are distinct without any assumption on the links: if rows i < j of the path were equal, the
 * walk would repeat from j what it did from i and reach the primary row j - i steps before step n, where it would
 * have stopped. And the check walk from rows[k] follows the path because rows[k] (1 <= rows[k] <= n, b4_inverse())
 * is one of its rows and the walk is a function of the row. The links of a column are also injective on the rows
 * other than the primary row (each holds a distinct rank), so no row off the path could merge into it anyway; the
 * argument does not need it.
 *
 * CLAUDE 2026-12-23 (lane SF): THE CHECK WALKS NO LONGER TAKE CHUNKS (lanes/S-verify-review.md finding 2,
 * lanes/S-verify-equiv.md finding 2). Was: a check walk's discarded bytes were written into chunks like a ruler
 * piece's, and the pool held nv chunks for them, so on valid inputs whose check walks were long (two long equal runs
 * under sampled rows, a period-128 text: check walks of 450,000 steps) the chunks ran out near the END of the walk,
 * and the chains then walked the whole block again (+9 to +44% decode). Now:
 *  Sink: a check walk writes its bytes into one sink chunk (all check walks share it; the bytes are never read) and
 *    records no fragment; only its end row and length are kept.
 *  Pool: the ruler pieces of a valid frame write exactly n bytes (their pieces tile the path). Every lane holds at
 *    most one partly filled chunk at a time and holds ruler chunks in one stretch (all check walks are handed out
 *    before any ruler piece, mw_next(), so a lane never leaves a ruler chunk for a check walk), so at most MW_LANES
 *    taken chunks are not full. If T chunks were taken, their room is n + (T - nco) MW_C, of which at most n is
 *    written and at most MW_LANES MW_C is unfilled, so T <= nco + MW_LANES: the pool of MW_LANES + 2 chunks never
 *    runs out on a valid frame. A valid frame therefore never falls back to the chains (malloc failure aside).
 *    (Rooms that mw_steal() hands out are parts of taken chunks, and a lane still holds one room at a time, retired
 *    lanes' rooms included, so the count holds with "room" for "chunk"; stealing only takes fewer chunks.)
 *  Ruler phase and check tail: mw_run() stops when every ruler piece is walked. On a valid frame with at most
 *    MW_LANES check walks (P4J frames: at most 15) none is left then: they all start in the first round, and the
 *    check walk from rows[k] ends where the ruler piece that contains rows[k] ends, so it is at most as long as that
 *    piece, which one lane walked whole within the ruler phase. So the check walks cost no extra rounds. (With more
 *    check walks, up to 63 from other callers of b4_inverse(), some start later and may be left.) A check walk left
 *    over is finished after the ranking (mw_finish()), and only if the ranking succeeded: every row 0..n is then on
 *    the path, so it reaches a ruler or the primary row within one piece's length.
 *  Termination: a ruler step writes one byte into a chunk (finite, as before); a check step runs only while a ruler
 *    lane runs, or in mw_finish() after a successful ranking; and, as a guard, a check walk from rows[k] longer than
 *    k*step steps cannot be valid (it would pass position 0, where the primary row stops it), so mw_run() and
 *    mw_finish() give up there (the chains then decide). A damaged frame thus costs at most the ruler phase, plus one
 *    piece's length per left-over check walk when the ranking succeeds, then the chains. */
/* CLAUDE 2026-12-19 (lane S): MWalk, the walk's state (one thread, no sharing).
 * CLAUDE 2026-12-23 (lane SF): + sink (the check walks' chunk), step (their limit k*step), rul (lanes on a ruler
 * piece), done (no piece left to hand out), and the check walks left when the ruler phase ends (nleft, lrow, lsid,
 * llen; see "Ruler phase and check tail" above). */
typedef struct {
    int s,np,nv,nsub,nfrag,maxfrag,next,abort;
    int rul,done,nleft;                 /* CLAUDE 2026-12-23 (lane SF) */
    uint32_t mask,prim;
    uint32_t step;                      /* CLAUDE 2026-12-23 (lane SF) */
    uint32_t *start,*end,*len,*pos;
    MFrag *frag;
    uint8_t *pool,*out;
    uint8_t *sink;                      /* CLAUDE 2026-12-23 (lane SF) */
    size_t n,nco,nchunk,chunk;
    uint32_t lrow[MW_LANES],llen[MW_LANES]; /* CLAUDE 2026-12-23 (lane SF) */
    int lsid[MW_LANES];                 /* CLAUDE 2026-12-23 (lane SF) */
    /* CLAUDE 2026-12-23 (lane SF): the free rooms retired ruler lanes left (mw_steal()) */
    uint8_t *flo[MW_LANES],*fhi[MW_LANES];
    int nfree;                          /* CLAUDE 2026-12-23 (lane SF) */
    int pair;                           /* CLAUDE 2026-12-24 (lane U): the pair walk (rooms of even size) */
} MWalk;
/* CLAUDE 2026-12-19 (lane S): mw_chunk(): the next chunk (the output buffer's, then the pool's) for a ruler piece */
static int mw_chunk(MWalk *W,uint8_t **lo,uint8_t **hi) {
    size_t q=W->chunk++;
    if(q>=W->nchunk) { W->abort=1; return 0; }
    if(q<W->nco) { *lo=W->out+q*MW_C; *hi=q+1==W->nco?W->out+W->n:*lo+MW_C; }
    else { *lo=W->pool+(q-W->nco)*MW_C; *hi=*lo+MW_C; }
    /* CLAUDE 2026-12-24 (lane U): the pair walk writes two bytes per step, so its rooms have an even size: the last
     * chunk of the output buffer, odd when n is odd, gives up its lowest byte (MW_C is even) */
    if(W->pair) *lo+=(size_t)(*hi-*lo)&1u;
    return 1;
}
/* CLAUDE 2026-12-19 (lane S): mw_frag(): a ruler piece's bytes in one chunk (placed after the ranking) */
static void mw_frag(MWalk *W,uint8_t *lo,int sub,uint32_t t0,uint32_t len) {
    if(!len) return;
    if(W->nfrag>=W->maxfrag) { W->abort=1; return; }
    /* CLAUDE 2026-12-23 (lane SF): an offset (MFrag.at), was the pointer lo */
    uint32_t at=lo>=W->out && lo<W->out+W->n?(uint32_t)(lo-W->out):(uint32_t)(W->n+(size_t)(lo-W->pool));
    W->frag[W->nfrag++]=(MFrag){at,(uint32_t)sub,t0,len};
}
/* CLAUDE 2026-12-23 (lane SF): mw_steal(): room for a ruler lane whose chunk is full once the output buffer's chunks
 * are all taken: the free room [lo, ptr) a retired ruler lane left (whole), else the lower half of the largest free
 * room [lo, ptr) another ruler lane holds (that lane fills its room downwards from ptr, so it keeps the upper half),
 * if that half is at least MW_C / 32 bytes; 0 if neither is there. Why: without it, the lanes' partly filled chunks
 * near the end of the walk sent about 20 lanes to the pool (20 chunks of 16 KiB + 128 freshly touched, about 0.3 MiB
 * of decode memory on tar__canterbury, lanes/SF.md), while the output buffer still had that much room in other or
 * retired lanes' chunks. Lanes [0, keep) are the ones already kept in this round of mw_run()'s bookkeeping, lanes
 * [from, lanes) the ones not yet looked at; the sink (check walks) is never used. Each lane still holds at most one
 * partly filled room, and a retired lane's room is either left as it was or held by one lane, so the pool bound
 * ("Pool" above) is unchanged. */
static int mw_steal(MWalk *W,uint8_t **lo,uint8_t *const *ptr,int keep,int from,int lanes,uint8_t **nlo,uint8_t **nhi) {
    if(W->nfree) { W->nfree--; *nlo=W->flo[W->nfree]; *nhi=W->fhi[W->nfree]; return 1; }
    int best=-1;
    size_t most=0;
    for(int v=0;v<lanes;v++) {
        if(v==keep) v=from;
        if(v>=lanes) break;
        if(lo[v]!=W->sink && (size_t)(ptr[v]-lo[v])>most) { most=(size_t)(ptr[v]-lo[v]); best=v; }
    }
    /* CLAUDE 2026-12-24 (lane U): the pair walk's rooms keep an even size: the half handed out is rounded down to an
     * even number of bytes (the victim's room [lo, ptr) is even, so its part stays even too); same as before otherwise */
    size_t half=W->pair?(most/2)&~(size_t)1:most/2;
    if(best<0 || half<MW_C/32) return 0;
    *nlo=lo[best]; *nhi=lo[best]+half;
    lo[best]+=half;
    return 1;
}
/* CLAUDE 2026-12-19 (lane S): mw_next(): the next piece to walk: the check walks first (short), then the rulers; -1
 * when none is left. CLAUDE 2026-12-23 (lane SF): this order is what keeps a lane from leaving a ruler chunk for a
 * check walk (the pool's bound, "Pool" above); `done` is set once none is left. */
static int mw_next(MWalk *W) {
    while(W->next<W->nsub) {
        int q=W->next++,id=q<W->nv?W->np+q:q-W->nv;
        if(W->start[id]!=UINT32_MAX) return id;
    }
    W->done=1; /* CLAUDE 2026-12-23 (lane SF) */
    return -1;
}
/* CLAUDE 2026-12-19 (lane S): mw_stop(): is r a ruler or the primary row (r = primary mod 2^s)? */
INV_INLINE uint32_t mw_stop(const MWalk *W,uint32_t r) { return (uint32_t)(((r^W->prim)&W->mask)==0); }
/* CLAUDE 2026-12-23 (lane SF): the most steps a valid check walk of piece v (from rows[v - np + 1]) can take */
static inline uint64_t mw_cap(const MWalk *W,int v) { return (uint64_t)(uint32_t)(v-W->np+1)*W->step; }
/* CLAUDE 2026-12-19 (lane S): visit() with the table addresses in locals. In visit() every byte store through `out`
 * may alias the Jobs record (a char store), so the compiler reloaded j->pk, j->chk or j->map at every step: two loads
 * more per step in the hot loop below, whose speed depends on how many steps fit in the core's window. Same values. */
INV_INLINE uint32_t mw_visit(const Jobs *j,const uint32_t *map,const uint8_t *pk,const uint32_t *chk,
                             const uint32_t *starts,uint32_t row,uint8_t *out,const int mode) {
    if(mode==3) {
        uint32_t e=inv_entry(pk,row);
        *out=(uint8_t)e;
        return chk[(row>>INV_K)<<8|(e&255)]+(e>>8);
    }
    if(mode==2) return visit(j,row,out,2);
    uint32_t v=map[row],c=(uint8_t)v;
    *out=(uint8_t)c;
    if(!mode) return (v>>8)+1;
    uint32_t first=starts[c];
    return first+(((v>>8)-first)&(MOD-1))+1;
}
/* CLAUDE 2026-12-24 (lane U): the pair table's rows (see "THE PAIR WALK" below). Entry of row r: 6 bytes at 6r,
 * little-endian, 48 bits:
 *   bits 0-7    b = L[LF(r)], the byte BEFORE L[r] in the text (0 when the entry is a single step)
 *   bits 8-15   a = L[r]
 *   bits 16-42  the next row: LF(LF(r)) for a pair step, LF(r) for a single step
 *   bit 43      PW_SGL: a single step (LF(r) is a stop row: a ruler or the primary row)
 * A step loads 8 bytes from 6r (the table ends with 8 bytes of padding), stores bits 0-15 as two bytes (b at the
 * lower address: the walk fills its rooms downwards, so b, the earlier text byte, goes below a) and takes bits 16-43
 * as the next row, the flag included: a lane that took a single step stops at once (its row is a stop row; the stop
 * test looks at the low s < 27 bits only), and the bookkeeping reads the flag from the row and clears it. */
#define PW_SGL (1u<<27)
#define PW_M27 ((1u<<27)-1u)
#define PW_M28 ((1u<<28)-1u)
static inline uint64_t pw_ld(const uint8_t *pp,uint32_t row) {
    uint64_t x;
    memcpy(&x,pp+(size_t)row*6,8);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_BIG_ENDIAN__
    x=__builtin_bswap64(x);
#endif
    return x;
}
static inline void pw_put(uint8_t *pp,uint32_t row,uint64_t e) {
    uint8_t b[8];
    for(int k=0;k<6;k++) b[k]=(uint8_t)(e>>(8*k));
    memcpy(pp+(size_t)row*6,b,6);
}
/* the two bytes of a step at p[0] (b) and p[1] (a) */
static inline void pw_st2(uint8_t *p,uint64_t x) { uint8_t b[2]={(uint8_t)x,(uint8_t)(x>>8)}; memcpy(p,b,2); }
INV_INLINE void mw_run(Jobs *j,MWalk *W,const int mode) {
    uint32_t row[MW_LANES],t0[MW_LANES];
    uint8_t *ptr[MW_LANES],*lo[MW_LANES],*ph[MW_LANES];
    int sid[MW_LANES],lanes=0;
    /* CLAUDE 2026-12-23 (lane SF): a check walk writes into the sink [sink, sh) and takes no chunk; rul counts the
     * lanes on a ruler piece */
    uint8_t *const sh=W->sink+MW_C;
    while(lanes<MW_LANES) {
        int s=mw_next(W);
        if(s<0) break;
        if(s>=W->np) { lo[lanes]=W->sink; ptr[lanes]=ph[lanes]=sh; } /* CLAUDE 2026-12-23 (lane SF): a check walk */
        else {
            uint8_t *hi;
            if(!mw_chunk(W,&lo[lanes],&hi)) return;
            ptr[lanes]=ph[lanes]=hi;
            W->rul++;
        }
        row[lanes]=W->start[s]; sid[lanes]=s; t0[lanes]=0;
        lanes++;
    }
    /* CLAUDE 2026-12-23 (lane SF): and until every ruler piece is walked (was: until every piece is); check walks
     * still running then are left to mw_finish() */
    while(lanes && !W->abort && (W->rul || !W->done)) {
        size_t common=SIZE_MAX,t=0;
        for(int i=0;i<lanes;i++) if((size_t)(ptr[i]-lo[i])<common) common=(size_t)(ptr[i]-lo[i]);
        if(mode==4) {
            /* CLAUDE 2026-12-24 (lane U): the pair walk: every step takes two bytes of room (rooms are even), so
             * `common` steps fit in every lane's room; lane i writes its step t at ptr[i] - 2(t + 1) */
            common/=2;
            const uint8_t *pp=j->pp;
            const uint32_t prim=W->prim,mask=W->mask;
            if(lanes==MW_LANES) {
                while(t<common) {
                    uint32_t hit=0;
                    const size_t t2=2*(t+1);
                    for(int i=0;i<MW_LANES;i++) {
                        const uint64_t x=pw_ld(pp,row[i]);
                        pw_st2(ptr[i]-t2,x);
                        const uint32_t r=(uint32_t)(x>>16)&PW_M28;
                        row[i]=r;
                        hit=(r^prim)&mask?hit:1u;
                    }
                    t++;
                    if(hit) break;
                }
                for(int i=0;i<MW_LANES;i++) ptr[i]-=2*t;
            } else {
                while(t<common) {
                    uint32_t hit=0;
                    for(int i=0;i<lanes;i++) {
                        const uint64_t x=pw_ld(pp,row[i]);
                        ptr[i]-=2;
                        pw_st2(ptr[i],x);
                        row[i]=(uint32_t)(x>>16)&PW_M28;
                        hit|=mw_stop(W,row[i]);
                    }
                    t++;
                    if(hit) break;
                }
            }
        } else if(lanes==MW_LANES) {
            /* CLAUDE 2026-12-19 (lane S): the full-width rounds, unrolled, with the tables and the stop test's two
             * values in locals; lane i writes at ptr[i] - 1 - t and ptr[] moves once after the rounds (was --ptr[i]
             * per step: a load and a store more per step) */
            const uint32_t *map=j->map,*chk=j->chk,*starts=j->starts;
            const uint8_t *pk=j->pk;
            const uint32_t prim=W->prim,mask=W->mask;
            /* unrolled for the 32-bit links; not for compact links (mode 3), where the unrolled loop measured about
             * 4% slower than the rolled one (inv_bench, webster 41 MB; lanes/S.md) */
#define MW_ROUND(UNROLL)             while(t<common) {                 uint32_t hit=0;                 const size_t t1=t+1;                 UNROLL                 for(int i=0;i<MW_LANES;i++) {                     const uint32_t r=mw_visit(j,map,pk,chk,starts,row[i],ptr[i]-t1,mode);                     row[i]=r;                     hit=(r^prim)&mask?hit:1u;                 }                 t=t1;                 if(hit) break;             }
#if defined(__clang__)
            if(mode==3) { MW_ROUND(_Pragma("clang loop unroll(disable)")) }
            else { MW_ROUND(_Pragma("clang loop unroll(full)")) }
#else
            MW_ROUND()
#endif
#undef MW_ROUND
            for(int i=0;i<MW_LANES;i++) ptr[i]-=t;
        } else {
            while(t<common) {
                uint32_t hit=0;
                for(int i=0;i<lanes;i++) { row[i]=visit(j,row[i],--ptr[i],mode); hit|=mw_stop(W,row[i]); }
                t++;
                if(hit) break;
            }
        }
        int keep=0;
        for(int i=0;i<lanes;i++) {
            int live=1,chk=sid[i]>=W->np; /* CLAUDE 2026-12-23 (lane SF): chk: a check walk (in the sink) */
            if(mw_stop(W,row[i])) { /* the piece ends at a ruler or at the primary row */
                /* CLAUDE 2026-12-24 (lane U): pair walk: a last step that was single wrote one byte, at ptr + 1 (ptr
                 * holds a byte that belongs to no piece); its flag is in the row (PW_SGL), cleared here */
                uint32_t sg=0;
                if(mode==4) { sg=row[i]>>27; row[i]&=PW_M27; }
                uint32_t len=(uint32_t)(ph[i]-ptr[i])-sg;
                if(!chk) mw_frag(W,ptr[i]+sg,sid[i],t0[i],len); /* CLAUDE 2026-12-23 (lane SF): ruler pieces only */
                W->end[sid[i]]=row[i]; W->len[sid[i]]=t0[i]+len;
                int s=mw_next(W);
                if(s<0) {
                    live=0; W->rul-=!chk;
                    /* CLAUDE 2026-12-23 (lane SF): a retired ruler lane's free room, for mw_steal() */
                    if(!chk && (size_t)(ptr[i]-lo[i])>=MW_C/32 && W->nfree<MW_LANES) {
                        W->flo[W->nfree]=lo[i]; W->fhi[W->nfree]=ptr[i]; W->nfree++;
                    }
                }
                else {
                    row[i]=W->start[s]; sid[i]=s; t0[i]=0;
                    /* CLAUDE 2026-12-23 (lane SF): a check walk goes on in the sink. A lane that leaves a check walk
                     * for a ruler piece takes a chunk; a ruler lane keeps its chunk (it never gets a check walk:
                     * mw_next() hands them out first; were it to, it would leave its chunk, so it is counted out). */
                    if(s>=W->np) { W->rul-=!chk; chk=1; lo[i]=W->sink; ptr[i]=ph[i]=sh; }
                    else if(chk) {
                        uint8_t *hi;
                        if(!mw_chunk(W,&lo[i],&hi)) return;
                        ptr[i]=ph[i]=hi;
                        W->rul++; chk=0;
                    } else ph[i]=ptr[i];
                }
            }
            if(live && ptr[i]==lo[i]) { /* the chunk is full: the piece goes on in a new chunk */
                uint32_t len=(uint32_t)(ph[i]-ptr[i]);
                if(chk) {
                    /* CLAUDE 2026-12-23 (lane SF): a check walk: the sink again; longer than k*step: not valid */
                    t0[i]+=len;
                    if(t0[i]>mw_cap(W,sid[i])) { W->abort=1; return; }
                    ptr[i]=ph[i]=sh;
                } else {
                    mw_frag(W,ptr[i],sid[i],t0[i],len);
                    t0[i]+=len;
                    uint8_t *hi;
                    /* CLAUDE 2026-12-23 (lane SF): once the output buffer's chunks are all taken, room from another
                     * lane first (mw_steal()), a pool chunk only if none has enough; was mw_chunk() alone */
                    if(W->chunk>=W->nco && mw_steal(W,lo,ptr,keep,i+1,lanes,&lo[i],&hi)) {}
                    else if(!mw_chunk(W,&lo[i],&hi)) return;
                    ptr[i]=ph[i]=hi;
                }
            }
            if(!live) continue;
            row[keep]=row[i]; t0[keep]=t0[i]; ptr[keep]=ptr[i]; lo[keep]=lo[i]; ph[keep]=ph[i]; sid[keep]=sid[i];
            keep++;
        }
        lanes=keep;
    }
    /* CLAUDE 2026-12-23 (lane SF): the check walks still running (all lanes left are check walks: rul == 0) */
    if(!W->abort)
        for(int i=0;i<lanes;i++) {
            W->lrow[W->nleft]=row[i]; W->lsid[W->nleft]=sid[i]; W->llen[W->nleft]=t0[i]+(uint32_t)(ph[i]-ptr[i]);
            W->nleft++;
        }
}
/* CLAUDE 2026-12-23 (lane SF): mw_finish(): the check walks mw_run() left, after a successful ranking (every row
 * 0..n is then on the path, so each reaches a ruler or the primary row); 0 if one exceeds k*step steps (a guard: it
 * cannot on a path). One step at a time: this runs only for walks of more than MW_LANES sampled rows (no P4J frame)
 * or on damaged rows. */
static int mw_finish(const Jobs *j,MWalk *W,const int mode) {
    for(int q=0;q<W->nleft;q++) {
        uint32_t r=W->lrow[q];
        uint64_t l=W->llen[q],cap=mw_cap(W,W->lsid[q]);
        while(!mw_stop(W,r)) {
            if(l>=cap) return 0;
            if(mode==4) { /* CLAUDE 2026-12-24 (lane U): the pair walk: two steps, or one (single) */
                uint32_t x=(uint32_t)(pw_ld(j->pp,r)>>16)&PW_M28;
                l+=2-(x>>27);
                r=x&PW_M27;
                continue;
            }
            r=visit(j,r,W->sink,mode);
            l++;
        }
        W->end[W->lsid[q]]=r; W->len[W->lsid[q]]=(uint32_t)l;
    }
    return 1;
}
/* CLAUDE 2026-12-19 (lane S): mask_walk(): 1 if it inverted the block, 0 if the caller must run the chains instead
 * (nothing of the links is changed then) */
/* CLAUDE 2026-12-24 (lane U): mask_walk2(j, tail): with tail == NULL lane S's walk as before (mask_walk()); with a
 * tail, the pair walk ("THE PAIR WALK" below): the same rulers, pieces, ranking, checks and placement, on the pair
 * table j->pp, with the walk's pool and tables in `tail` (the end of the caller's scratch, mw_size2(n, count, 1).bytes
 * at least) instead of a malloc. */
static int mask_walk2(Jobs *j,uint8_t *tail) {
    const int pair=tail!=NULL;
    MSize z=mw_size2(j->n,j->count,pair);
    uint8_t *mem=pair?tail:malloc(z.bytes);
    if(!mem) return 0;
    MWalk W;
    memset(&W,0,sizeof W);
    W.pair=pair;
    uint8_t *m=mem;
    W.pool=m; m+=(z.nchunk-z.nco)*MW_C;
    W.sink=m; m+=MW_C; /* CLAUDE 2026-12-23 (lane SF) */
    W.start=(uint32_t *)(void *)m; m+=(size_t)z.nsub*sizeof(uint32_t);
    W.end=(uint32_t *)(void *)m; m+=(size_t)z.nsub*sizeof(uint32_t);
    W.len=(uint32_t *)(void *)m; m+=(size_t)z.nsub*sizeof(uint32_t);
    W.pos=(uint32_t *)(void *)m; m+=(size_t)z.np*sizeof(uint32_t);
    W.frag=(MFrag *)(void *)(((uintptr_t)m+15)&~(uintptr_t)15);
    W.s=z.s; W.np=z.np; W.nv=z.nv; W.nsub=z.nsub; W.maxfrag=z.maxfrag;
    W.mask=(1u<<z.s)-1u; W.prim=(uint32_t)j->rows[0];
    W.out=j->out; W.n=(size_t)j->n; W.nco=z.nco; W.nchunk=z.nchunk;
    W.step=(uint32_t)j->step; /* CLAUDE 2026-12-23 (lane SF): mw_cap() */
    /* rulers: the rows r = m 2^s + (primary mod 2^s), 1 <= r <= n, r != primary, in slot m; row 0 in slot np-1 */
    for(int i=0;i<z.np-1;i++) {
        uint32_t r=(uint32_t)i<<z.s|(W.prim&W.mask);
        W.start[i]=r>=1 && r<=(uint32_t)j->n && r!=W.prim?r:UINT32_MAX;
    }
    W.start[z.np-1]=0;
    int good=1;
    for(int k=1;k<j->count;k++) {
        uint32_t r=(uint32_t)j->rows[k];
        if(r==W.prim) good=0;
        W.start[z.np+k-1]=(r^W.prim)&W.mask?r:UINT32_MAX; /* a ruler row is checked by its own piece's position */
    }
    for(int i=0;i<z.nsub;i++) W.len[i]=UINT32_MAX;
    if(good) {
        if(pair) mw_run(j,&W,4); /* CLAUDE 2026-12-24 (lane U) */
        else if(j->pk) mw_run(j,&W,3);
        else if(j->wide) mw_run(j,&W,2);
        else if(j->n>MOD) mw_run(j,&W,1);
        else mw_run(j,&W,0);
        good=!W.abort;
    }
    /* rank the pieces from piece 0 (position n) along their ends: one path through every ruler to position 0 */
    if(good) {
        int live=0,seen=0,cur=z.np-1;
        for(int i=0;i<z.np;i++) { W.pos[i]=UINT32_MAX; live+=W.start[i]!=UINT32_MAX; }
        uint32_t at=(uint32_t)j->n;
        for(;;) {
            if(cur<0 || cur>=z.np || W.start[cur]==UINT32_MAX || W.pos[cur]!=UINT32_MAX || W.len[cur]==UINT32_MAX ||
               W.len[cur]>at) { good=0; break; }
            W.pos[cur]=at; seen++;
            at-=W.len[cur];
            uint32_t e=W.end[cur];
            if(e==W.prim) { good=at==0 && seen==live; break; }
            if((e^W.prim)&W.mask) { good=0; break; }
            cur=(int)(e>>z.s); /* < np-1 (e <= n + 1 and the rulers' slots cover 0..n >> s; n + 1 fails below) */
        }
    }
    /* CLAUDE 2026-12-23 (lane SF): the check walks the ruler phase left (none on a valid P4J frame) */
    if(good && W.nleft) good=mw_finish(j,&W,pair?4:j->pk?3:j->wide?2:j->n>MOD?1:0); /* CLAUDE 2026-12-24 (lane U): 4 */
    /* the sampled rows: rows[k] must be the row at text position k*step */
    for(int k=1;good && k<j->count;k++) {
        uint32_t r=(uint32_t)j->rows[k],want=(uint32_t)k*(uint32_t)j->step;
        if(!((r^W.prim)&W.mask)) { good=W.pos[r>>z.s]==want; continue; } /* r <= n, r != primary: a ruler */
        int v=z.np+k-1;
        uint32_t e=W.end[v],l=W.len[v],pe;
        if(l==UINT32_MAX) { good=0; break; }
        if(e==W.prim) pe=0;
        else if((e^W.prim)&W.mask || (e>>z.s)>=(uint32_t)z.np-1 || W.pos[e>>z.s]==UINT32_MAX) { good=0; break; }
        else pe=W.pos[e>>z.s];
        good=(uint64_t)pe+l==want;
    }
    if(good) {
        uint8_t *scr=(uint8_t *)j->map; /* the links are dead now; they hold at least n bytes */
        memcpy(scr,W.out,W.n);
        for(int k=0;k<W.nfrag;k++) {
            const MFrag *f=W.frag+k;
            /* a check walk: its bytes are not part of the output (CLAUDE 2026-12-23 (lane SF): no longer recorded) */
            if(f->sub>=(uint32_t)z.np) continue;
            /* CLAUDE 2026-12-23 (lane SF): from the offset f->at (was the pointer f->lo) */
            const uint8_t *from=f->at<W.n?scr+f->at:W.pool+(f->at-W.n);
            memcpy(W.out+(W.pos[f->sub]-f->t0-f->len),from,f->len);
        }
    }
    if(!pair) free(mem); /* CLAUDE 2026-12-24 (lane U): the pair walk's memory is the caller's */
    return good;
}
static int mask_walk(Jobs *j) { return mask_walk2(j,NULL); } /* CLAUDE 2026-12-24 (lane U) */
/* CLAUDE 2026-12-18 (lane M) M2: the walk, after the links are built (every mode): the ruling set above with two or
 * more threads and n >= RULE_MIN, else (and whenever the ruling set does not accept) the chains, as before. */
/* CLAUDE 2026-12-19 (lane S): and on one thread the multi-start walk above for columns of at least MW_MIN bytes with
 * at least two sampled rows (the P4J frame's 8 or 16; a P4B1 frame's single row keeps the chains, so Codex's P4B1
 * decode heap is unchanged) */
/* CLAUDE 2026-12-24 (lane U): nomw = 1 skips the multi-start walk (the pair walk's fallback, b4_inverse_pair(): the
 * chains decide, as they do whenever mask_walk() does not accept, and nothing is allocated) */
static int run_walk(Jobs *j,int threads,int nomw) {
    if(threads==1 && !nomw && j->n>=MW_MIN && j->count>=2 && j->count<=RULE_ROWS && mask_walk(j)) return 0;
    if(threads>=2 && j->n>=RULE_MIN && j->count<=RULE_ROWS && rule_walk(j,threads)) return 0;
    j->tasks=threads<j->count?threads:j->count;
    if(j->tasks<(j->count+MAX_LANES-1)/MAX_LANES) j->tasks=(j->count+MAX_LANES-1)/MAX_LANES;
    memset(j->bad,0,sizeof j->bad);
    kolmo_par_for(threads,j->tasks,walk,j);
    for(int i=0;i<threads;i++) if(j->bad[i]) return -1;
    return 0;
}
/* CLAUDE 2026-12-24 (lane U): b4_inverse()'s body, with nomw (run_walk()); b4_inverse() passes 0, as before */
static int inverse_any(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,const int32_t *rows,int threads,
                       int nomw);
int b4_inverse(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,const int32_t *rows,int threads) {
    return inverse_any(src,out,a,n,step,rows,threads,0);
}
static int inverse_any(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,const int32_t *rows,int threads,
                       int nomw) {
    /* CLAUDE 2026-12-17 (lane C): any step >= 1 (Codex: step == n or a power of two >= 2). P4J1 passes
     * step = ceil(n/R); the rows are at text positions k*step, k = 0..count-1, as before. */
    if(!src || !out || !a || !rows || n<0 || n>B4_MAX || step<1) return -1;
    if(!n) return rows[0]?-1:0;
    int count=1+(n-1)/step;
    for(int i=0;i<count;i++) if(rows[i]<1 || rows[i]>n) return -1;
    threads=threads<1?1:threads>MAX_TEAM?MAX_TEAM:threads;
    /* CLAUDE 2026-12-18 (lane M): INV_THREAD_MIN (65536, as before; 1024 in P4J_TEST_SCALE builds, so that the tests
     * reach the threaded counting and the ruling-set walk with small inputs); was the literal 65536 */
    if(n<INV_THREAD_MIN) threads=1;
    Jobs j={.src=src,.out=out,.map=(uint32_t *)a,.rows=rows,.n=n,
            .step=step,.count=count,.tiles=SUB*threads}; /* CLAUDE 2026-12-18 (lane M) M3: was .tiles=threads */
    if(n>INV_COMPACT_MIN) {
        /* CLAUDE 2026-12-18 (lane M) M1: compact links (see "Compact links" above). Counting pass per block of
         * 2^INV_K rows (in parallel, whole blocks per task), then chk = 1 + starts[c] + the counts of the blocks
         * before (one sequential pass, 256 per block), then the entries (in parallel), then the same walk as the
         * other modes. `a` holds b4_inverse_scratch(n) bytes: chk first, then the packed entries. */
        j.chk=(uint32_t *)a;
        j.pk=(uint8_t *)a+inv_chk_bytes(n);
        j.nblk=(int)(((uint32_t)n+1)>>INV_K)+1;
        j.ptiles=j.nblk<threads*4?j.nblk:threads*4;
        kolmo_par_for(threads,j.ptiles,hist_c,&j);
        uint32_t run[256]={0},base=1;
        for(int b=0;b<j.nblk;b++)
            for(int c=0;c<256;c++) run[c]+=j.chk[(size_t)b*256+c];
        for(int c=0;c<256;c++) { uint32_t t=run[c]; run[c]=base; base+=t; }
        for(int b=0;b<j.nblk;b++) {
            uint32_t *h=j.chk+(size_t)b*256;
            for(int c=0;c<256;c++) { uint32_t t=h[c]; h[c]=run[c]; run[c]+=t; }
        }
        kolmo_par_for(threads,j.ptiles,fill_c,&j);
        return run_walk(&j,threads,nomw);
    }
    kolmo_par_for(threads,threads,histogram,&j); /* CLAUDE 2026-12-18 (lane M) M3: SUB tiles per task; was j.tiles tasks */
    uint32_t base=0;
    for(int c=0;c<256;c++) {
        j.starts[c]=base;
        for(int id=0;id<j.tiles;id++) {
            uint32_t x=j.bins[id][c];
            j.bins[id][c]=base;
            base+=x;
        }
        if(base-j.starts[c]>MOD) j.wide=1;
    }
    /* Even for inconsistent in-range samples, the hole maps to a valid
     * rank. Never read uninitialised scratch during the bounded walk. */
    kolmo_par_for(threads,threads,links,&j); /* CLAUDE 2026-12-18 (lane M) M3: SUB tiles per task; was j.tiles tasks */
    j.map[rows[0]]=j.map[0];
    /* CLAUDE 2026-12-18 (lane K) K3: was: in wide mode with src == out, a copy of the column (malloc(n)), because
     * visit() read the column during the walk; now visit() takes the byte from the LF value, using this table. */
    if(j.wide) {
        int bits=0;
        while(bits<31 && ((uint32_t)n-1)>>bits) bits++;
        j.sh=bits>12?bits-12:0;
        int c=0;
        for(uint32_t k=0;k<=(((uint32_t)n-1)>>j.sh)+1;k++) {
            uint64_t r=(uint64_t)k<<j.sh;
            while(c<255 && j.starts[c+1]<=r) c++;
            j.tbl[k]=(uint8_t)c;
        }
    }
    /* CLAUDE 2026-12-17 (lane C): one task per thread when there are enough chains, never more than MAX_LANES
     * chains in a task (Codex: one task per LANES=4 chains). With one thread and R <= 16 rows, one task walks
     * all R chains interleaved. */
    /* CLAUDE 2026-12-18 (lane M) M2: run_walk() (the ruling set on 2+ threads, else these chains); was the
     * kolmo_par_for of walk() below, which run_walk() still runs:
     *   j.tasks=threads<count?threads:count;
     *   if(j.tasks<(count+MAX_LANES-1)/MAX_LANES) j.tasks=(count+MAX_LANES-1)/MAX_LANES;
     *   kolmo_par_for(threads,j.tasks,walk,&j); then -1 if any j.bad[] */
    return run_walk(&j,threads,nomw);
}
/* CLAUDE 2026-12-24 (lane U): THE PAIR WALK (b4_inverse_pair()): two text bytes per dependent load, one thread.
 *
 * Why: on one thread the inverse is bound by the walk's dependent cache misses: one miss per output byte, at most
 * MW_LANES = 32 in flight (lane S's mask_walk(), above). If each row of the table gives the row TWO steps ahead and
 * both bytes, the same walk takes half the misses per byte. This is the "super-alphabet" idea of Karkkainen, Kempa and
 * Puglisi, "Slashing the time for BWT inversion" (DCC 2012): invert over pairs of symbols, so that one access of the
 * LF table yields two symbols. The table here is built from that description and the textbook LF mapping (Burrows and
 * Wheeler, SRC report 124, 1994), not from any library's code.
 *
 * The table: for every row r (0..n; the primary row p excepted) its byte a = L[r], the next row u = LF(r), and, when
 * u is not the primary row, b = L[u] and LF2(r) = LF(u). Counting gives LF2 without walking (no dependent loads):
 *   LF(u) = starts[b] + 1 + #{rows r' < u, r' != p, L[r'] = b}.
 * The rows below u split into row 0, the rows of the buckets of the bytes a' < a, and the rows of bucket a below u.
 * Bucket a' holds the rows LF(w) of the rows w with L[w] = a', in the order of w, and such a row has byte b exactly
 * when w's pair (a', L[LF(w)]) is (a', b). So with H[a'][b] = the number of rows w with that pair,
 *   LF2(r) = starts[b] + 1 + [L[0] == b] + sum over a' < a of H[a'][b] + #{w < r with the pair (a, b)},
 * a counting sort of the rows by (a, b) inside each target bucket b: pass 1 (pw_links()) computes a, u, b and H for
 * every row, in four tiles in lockstep as histogram() and links() do (lane M's M3: the runs of a column would chain
 * every counter increment otherwise), with per-tile H tables; the prefix sums give each tile's first LF2 per pair;
 * pass 2 (pw_final()) assigns the LF2 values in row order. b is read from the column at u, a load per row that no
 * other load waits for. Every value is an integer function of the column and p: no thread count, no CPU dependence.
 *
 * Stops: the walk is lane S's mask_walk() with its rulers, its stop test ((r ^ p) & (2^s - 1)) == 0 and its pieces
 * and ranking unchanged. A pair step must not jump over a stop row, so a row r whose u = LF(r) is a stop row (a ruler
 * or the primary row) gets a SINGLE entry: its byte a and u, flagged PW_SGL (pw_final()). The walk then visits
 * exactly the rows mask_walk() visits that end a piece, writes exactly the same bytes in the same order, and every
 * piece ends on the same row with the same length, so the ranking, the checks of the sampled rows and the placement
 * are mask_walk()'s, and the verdict is mask_walk()'s, which is the chains' (argument at "THE WALK ON ONE THREAD").
 * Writing: a step stores two bytes (b below a) at ptr - 2; a single step stores a at ptr - 1 and one byte that belongs
 * to no piece at ptr - 2, which stays unused (the lane's next piece writes below it; mw_run(), the flag).
 * So every step takes two bytes of room, every room has an even size (mw_chunk(), mw_steal()), and the pool has
 * ceil((np + 1) / MW_C) chunks more than lane S's (mw_size2(): at most one unused byte per ruler piece plus one for
 * an odd n). The pool argument ("Pool" above) is otherwise unchanged: a valid frame never falls back.
 *
 * Memory: the caller's scratch (b4_inverse_pair_scratch(n)): the table, 6 bytes per row, 6(n + 1) + 8 bytes, then a
 * tail that holds first the four H tables (1 MiB) and then the walk's pool and tables (mw_size2(n, 64, 1)), so the
 * pair walk allocates nothing itself. Against b4_inverse()'s 4(n + 1) bytes of links plus mask_walk()'s malloc, that
 * is 2n + 6 bytes more (+ about 0.2 MiB): the frame (frame.c) uses it only when its predicted peak allows.
 * Fallback: if the walk does not accept (a damaged frame), the column is restored from the table (byte a of every row,
 * when the inverse runs in place and the walk has overwritten it) and the chains run on new links in the same
 * scratch, without the multi-start walk (inverse_any(..., nomw = 1)): the same verdict and bytes as b4_inverse(). */
int b4_inverse_pair_ok(int n,int count) {
    return n>=MW_MIN && n<(1<<27)-1 && count>=2 && count<=RULE_ROWS;
}
static size_t pw_table(int n) { return ((((size_t)n+1)*6+8)+15)&~(size_t)15; }
static size_t pw_tail(int n) {
    size_t h=(size_t)SUB<<18,w=mw_size2(n,RULE_ROWS,1).bytes; /* SUB tables of 65,536 32-bit counts */
    return h>w?h:w;
}
size_t b4_inverse_pair_scratch(int n) {
    size_t o=b4_inverse_scratch(n);
    if(n<=0) return o;
    size_t s=pw_table(n)+pw_tail(n);
    return s>o?s:o;
}
/* pass 1: a, u = LF(r), b = L[u] (0 when u is the primary row) of every row, into its entry (u where LF2 goes later),
 * and the pair counts of each tile */
static void pw_links(Jobs *j,uint32_t *H) {
    int lo[SUB],len[SUB],m=INT32_MAX;
    uint32_t *h[SUB],*hh[SUB];
    const uint32_t p=(uint32_t)j->rows[0];
    const uint8_t *src=j->src;
    uint8_t *pp=j->pp;
    for(int q=0;q<SUB;q++) {
        int hi=(int)((int64_t)j->n*(q+1)/SUB);
        lo[q]=(int)((int64_t)j->n*q/SUB); len[q]=hi-lo[q]; h[q]=j->bins[q]; hh[q]=H+((size_t)q<<16);
        if(len[q]<m) m=len[q];
    }
#define PWL(q,i) do { uint32_t x=(uint32_t)(lo[q]+(i)),a=src[x],u=h[q][a]++ +1u,b=0; \
        if(u!=p) { b=src[u-(u>p)]; hh[q][a<<8|b]++; } \
        pw_put(pp,x+(x>=p),(uint64_t)(b|a<<8)|(uint64_t)u<<16); } while(0)
    for(int i=0;i<m;i++) { PWL(0,i); PWL(1,i); PWL(2,i); PWL(3,i); }
    for(int q=0;q<SUB;q++) for(int i=m;i<len[q];i++) PWL(q,i);
#undef PWL
}
/* pass 2: the final entries: LF2 from each tile's running base per pair, or a single step to u when u is a stop row */
static void pw_final(Jobs *j,uint32_t *H,uint32_t mask) {
    int lo[SUB],len[SUB],m=INT32_MAX;
    uint32_t *hh[SUB];
    const uint32_t p=(uint32_t)j->rows[0];
    uint8_t *pp=j->pp;
    for(int q=0;q<SUB;q++) {
        int hi=(int)((int64_t)j->n*(q+1)/SUB);
        lo[q]=(int)((int64_t)j->n*q/SUB); len[q]=hi-lo[q]; hh[q]=H+((size_t)q<<16);
        if(len[q]<m) m=len[q];
    }
#define PWF(q,i) do { uint32_t x=(uint32_t)(lo[q]+(i)),r=x+(x>=p),u,idx; uint64_t e=pw_ld(pp,r); \
        u=(uint32_t)(e>>16)&PW_M28; \
        if(u==p) idx=p|PW_SGL; \
        else { uint32_t v=hh[q][(uint32_t)e&0xffffu]++; idx=(u^p)&mask?v:u|PW_SGL; } \
        pw_put(pp,r,(e&0xffffu)|(uint64_t)idx<<16); } while(0)
    for(int i=0;i<m;i++) { PWF(0,i); PWF(1,i); PWF(2,i); PWF(3,i); }
    for(int q=0;q<SUB;q++) for(int i=m;i<len[q];i++) PWF(q,i);
#undef PWF
}
int b4_inverse_pair(const uint8_t *src,uint8_t *out,int32_t *a,int n,int step,const int32_t *rows) {
    if(!src || !out || !a || !rows || n<0 || n>B4_MAX || step<1) return -1;
    if(!n) return rows[0]?-1:0;
    int count=1+(n-1)/step;
    if(!b4_inverse_pair_ok(n,count)) return b4_inverse(src,out,a,n,step,rows,1);
    for(int i=0;i<count;i++) if(rows[i]<1 || rows[i]>n) return -1;
    Jobs j={.src=src,.out=out,.map=(uint32_t *)a,.rows=rows,.n=n,.step=step,.count=count,.tiles=SUB};
    j.pp=(uint8_t *)a;
    uint8_t *tail=j.pp+pw_table(n);
    uint32_t *H=(uint32_t *)(void *)tail;
    const uint32_t p=(uint32_t)rows[0];
    /* the byte counts per tile and their bases, as in b4_inverse() (inverse_any()) */
    histogram(&j,0,0);
    uint32_t base=0;
    for(int c=0;c<256;c++) {
        j.starts[c]=base;
        for(int id=0;id<j.tiles;id++) { uint32_t x=j.bins[id][c]; j.bins[id][c]=base; base+=x; }
    }
    memset(H,0,(size_t)SUB<<18);
    pw_links(&j,H);
    /* each tile's first LF2 per pair (a, b): target bucket b, then a, then the tiles in row order */
    for(uint32_t b=0;b<256;b++) {
        uint32_t run=j.starts[b]+1u+(src[0]==b);
        for(uint32_t c=0;c<256;c++)
            for(int q=0;q<SUB;q++) { uint32_t *x=H+((size_t)q<<16)+(c<<8|b),t=*x; *x=run; run+=t; }
    }
    uint32_t mask=(1u<<mw_size2(n,count,1).s)-1u;
    pw_final(&j,H,mask);
    pw_put(j.pp,p,0);                         /* the primary row: never left by a valid walk */
    memset(j.pp+(size_t)(n+1)*6,0,8);         /* the padding the 8-byte load of row n reads */
    if(mask_walk2(&j,tail)) return 0;
    /* not accepted: restore the column if the walk wrote over it, then the chains decide (as for b4_inverse()) */
    if(src==out)
        for(uint32_t r=0;r<=(uint32_t)n;r++) if(r!=p) out[r-(r>p)]=(uint8_t)(pw_ld(j.pp,r)>>8);
    return inverse_any(src,out,a,n,step,rows,1,1);
}
