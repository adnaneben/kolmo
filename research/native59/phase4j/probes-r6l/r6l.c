/* SPDX-License-Identifier: Apache-2.0
 *
 * r6l.c: the R6-LMS probe of round 6 (plan/ROUND6.md, section 3, "R6-LMS probe"; lanes/D2.md). Probe only: nothing
 * here is used by the codec.
 *
 * QUESTION. Can a same-frames suffix sort close lite's encode gap to bsc (F4: about -2,882 Mc on the panel) by sorting
 * the boundary (LMS) positions directly instead of inducing them? Today's byte level (sort.c, SA-IS of Nong, Zhang and
 * Chan, IEEE TC 2011) seeds the boundaries in their buckets, runs a first induction (two sweeps over all n slots) to
 * sort the LMS substrings, compacts them, names them, sorts the reduced string (try_ls() / sort_ids()), and runs the
 * final induction. Itoh and Tanaka ("An efficient method for in memory construction of suffix arrays", SPIRE 1999),
 * and the prose description of DivSufSort by Fischer and Kurpicz ("Dismantling DivSufSort", PSC 2017; prose only, no
 * code of divsufsort or libsais was read or reproduced), sort a subset of the suffixes by string sorting and induce
 * the rest. Here the subset is SA-IS's own boundaries, so everything after the compaction is today's code.
 *
 * WHAT THE PROBE DOES (r6l_sa(), one thread). Only the steps between the classification and the naming change:
 *   1. classification and boundary bitmap: sort.c's classify_bytes() and its boundary loop (unchanged, included);
 *   2. bucket the m boundaries by their first two bytes (a counting sort on T[i] << 8 | T[i+1]; a boundary i is at
 *      most n-2, since n-1 is large);
 *   3. inside each bucket, multikey quicksort (Bentley and Sedgewick, "Fast algorithms for sorting and searching
 *      strings", SODA 1997) of the LMS substrings T[i .. next boundary], six symbols per step taken from one 8-byte
 *      load; groups of at most 16 by insertion sort with the same comparison. No depth limit is needed: the
 *      comparison of two LMS substrings stops at the shorter one's end, so the work is bounded by the substrings'
 *      total length (n + m) times the partition depth, and a group of equal finished keys is a set of equal
 *      substrings (one name). (The plan allowed a depth limit with lane N's ls_sort() for deep groups; ls_sort()
 *      is used one level down instead, on the reduced string, exactly as today.)
 *   4. lc[c] (boundaries whose first byte is c) for lane N's block seeding, from the bucket counts.
 *   Then today's naming, reduced string, try_ls()/sort_ids(), map-back, seeding and final induction, copied from
 *   sort_level() (wide = 0, no thread team). Equal substrings may sit in another order than after today's induction,
 *   but they get one name, and distinct substrings are ordered as the suffixes they start, so the names, the reduced
 *   string and the final suffix array are today's (checked against b4_sa() on every input).
 *
 * THE ORDER OF LMS SUBSTRINGS. A symbol at offset k of the substring of boundary i is coded 2c + 1 + e (10 bits),
 * e = 1 at the substring's last symbol (the next boundary); after the end, 0. The substring running into the implicit
 * terminal (the last one) codes the terminal as 0. Why "end" sorts after "not end" at an equal symbol: if X is a
 * proper prefix (in symbols) of Y, X's last position a is a boundary (small); in Y, position a-1 is large (T[a-1] >
 * T[a], as in X) and position a is then not a boundary, so it is large; a small suffix sorts after a large one with
 * the same first symbol (Ko and Aluru 2003; Nong, Zhang and Chan 2011), so X's suffix > Y's. With this order the
 * LMS substring order is consistent with the suffix order of the boundaries, which is all SA-IS's naming needs.
 *
 * MEMORY: no buffer beyond today's sorter: the boundaries are sorted in place in order[0..m), the substring lengths
 * kept in order[m + i/2] (free until the naming, which overwrites them with the names: lane A's C1 slot), and the
 * two-byte bucket table (65,537 int32, 256 KiB) is allocated (today's seeding needs none). The key-buffer variant
 * (R6L_CACHE=1, csort()) allocates 16 bytes per boundary of the largest two-byte bucket in addition (7.7 MiB on
 * webster's first 32 MiB).
 *
 * THREE ARMS (environment): substring mode (default, mkqs()); substring mode with the key buffer (R6L_CACHE=1);
 * the plan's own route as a lower bound (R6L_SUFFIX=D: LMS suffixes sorted to depth D, no suffix array; see g_depth).
 *
 * Usage: r6l check FILE...          r6l_sa() == b4_sa(T, 1) on each file's first 32 MiB and three slices, then on
 *                                   generated hard inputs (vab.c's generator) at sizes around the thresholds
 *        r6l time REPS FILE...      b4_sa() and r6l_sa() alternated, minimum over REPS of the process's cycles
 *                                   (proc_pid_rusage) and wall ns per byte, per file and summed
 *        r6l timegen REPS N         the same on generated kinds of N bytes
 * WHO: Claude, 2026-12-24, lane D2's fallback slot (round 6). New file; not Codex code.
 * Development probe: none of its numbers are timing evidence (BRIEF rule 4). */
#include "../sort.c"
#include <stdio.h>
#include <time.h>
#if defined(__APPLE__)
#include <libproc.h>
#include <unistd.h>
static uint64_t cycles(void) {
    struct rusage_info_v4 ri;
    if(proc_pid_rusage(getpid(),RUSAGE_INFO_V4,(rusage_info_t *)&ri)) return 0;
    return ri.ri_cycles;
}
#else
static uint64_t cycles(void) { return 0; }
#endif

/* the 60-bit key of six symbols of boundary i's substring from offset d (see the header); L = substring length
 * (inclusive of the closing boundary) or 0 for the last substring, which runs into the terminal. *fin = 1 when the
 * substring ends inside these six symbols. */
INLINE uint64_t lkey(const uint8_t *T,int n,int i,int d,int L,int *fin) {
    /* number of real symbols available from offset d, and the offset of the end mark within the chunk */
    int avail=L?L-d:n-i-d;          /* symbols left: offsets d .. d+avail-1 */
    uint64_t w;
    const int p=i+d;
    if(p+8<=n) { memcpy(&w,T+p,8); w=__builtin_bswap64(w); }
    else { w=0; for(int k=0;k<8 && p+k<n;k++) w|=(uint64_t)T[p+k]<<(56-8*k); }
    uint64_t key=0;
    for(int k=0;k<6;k++) {
        uint64_t c=(w>>(56-8*k))&255;
        uint64_t code=k<avail?2*c+1+(uint64_t)(L && k==avail-1):0;
        key=key<<10|code;
    }
    /* the end mark (L > 0) is the chunk's symbol avail-1; the terminal (L == 0) is position avail, inside the chunk
     * only when avail <= 5 */
    *fin=L?avail<=6:avail<=5;
    return key;
}
/* stage cycles of the probe, summed: [0] classification, boundaries, two-byte buckets and lengths; [1] the multikey
 * quicksort (the part that replaces today's seeding, first induction and compaction together with [0]'s buckets) */
static uint64_t g_stage[4],g_c0;  /* [2] naming .. map-back, [3] final seeding and induction (substring mode) */
/* Suffix mode (R6L_SUFFIX=D in the environment, D > 0): the bound of the plan's route (Itoh and Tanaka 1999: sort
 * the LMS SUFFIXES by string sorting, then seed and induce once). Each boundary's key runs to the end of the text
 * (L = 0), the sort stops at depth D symbols (groups still equal there are left as they are: the plan hands them to
 * ls_sort(), whose cost is not counted), and r6l_sa() returns right after the sort without a suffix array. The time
 * of classification + buckets + this sort, plus the final seeding and induction measured in substring mode on the
 * same input, is a LOWER BOUND of the plan's route. */
static int g_depth;
static int g_cache;        /* variant 2 (R6L_CACHE=1): keys cached per group, see csort() */
static size_t g_bufbytes;  /* its buffer's size in the last call */
static int g_m;            /* boundaries in the last call */
static int g_n;
static const uint8_t *g_T;
static int32_t *g_len; /* order + m: length of boundary i at g_len[i/2] - m.. (see r6l_sa) */
INLINE int blen(int i) { return g_len[i>>1]; }
/* compare the substrings of boundaries a and b from offset d: <0, 0 (equal substrings), >0 */
static int lcmp(int a,int b,int d) {
    for(;;d+=6) {
        if(g_depth && d>=g_depth) return 0;
        int fa,fb;
        uint64_t ka=lkey(g_T,g_n,a,d,blen(a),&fa),kb=lkey(g_T,g_n,b,d,blen(b),&fb);
        if(ka!=kb) return ka<kb?-1:1;
        if(fa) return 0; /* equal keys with an end inside: equal substrings */
    }
}
static void isort(int32_t *a,int k,int d) {
    for(int i=1;i<k;i++) {
        int v=a[i],j=i;
        for(;j>0 && lcmp(a[j-1],v,d)>0;j--) a[j]=a[j-1];
        a[j]=v;
    }
}
/* Bentley and Sedgewick's multikey quicksort on 60-bit keys: three-way partition by the pivot's key at depth d,
 * then < and > at the same depth, = at depth d+6 unless the pivot's substring ended (all = are then equal). */
static void mkqs(int32_t *a,int k,int d) {
    while(k>16) {
        if(g_depth && d>=g_depth) return;
        int f;
        uint64_t k0=lkey(g_T,g_n,a[0],d,blen(a[0]),&f),k1=lkey(g_T,g_n,a[k/2],d,blen(a[k/2]),&f),
                 k2=lkey(g_T,g_n,a[k-1],d,blen(a[k-1]),&f);
        uint64_t piv=k0<k1?(k1<k2?k1:(k0<k2?k2:k0)):(k0<k2?k0:(k1<k2?k2:k1));
        /* Dijkstra's three-way partition: [0,lt) < piv, [lt,i) == piv, (gt,k) > piv */
        int lt=0,i=0,gt=k-1,pfin=0;
        while(i<=gt) {
            if(i+8<=gt) __builtin_prefetch(g_T+a[i+8]+d);
            int fi;
            uint64_t ki=lkey(g_T,g_n,a[i],d,blen(a[i]),&fi);
            if(ki<piv) { int t=a[lt]; a[lt]=a[i]; a[i]=t; lt++; i++; }
            else if(ki>piv) { int t=a[gt]; a[gt]=a[i]; a[i]=t; gt--; }
            else { pfin=fi; i++; }
        }
        int ne=gt+1-lt;
        /* the two outer parts at this depth (smaller by recursion would bound the stack; the middle part loops) */
        mkqs(a,lt,d);
        mkqs(a+gt+1,k-gt-1,d);
        if(pfin || ne<=1) return;
        a+=lt; k=ne; d+=6;
    }
    if(k>1) isort(a,k,d);
}

/* Variant 2 (R6L_CACHE=1 in the environment): each group's keys are read once per depth into a buffer of (key,
 * position) pairs (one 8-byte load per boundary, prefetched 16 ahead in a sequential walk of the group), the pairs are
 * sorted by key (quicksort, median of three, insertion sort below 16), the positions written back, and every run of
 * equal unfinished keys is sorted again six symbols deeper. Same order as mkqs() up to the order of equal
 * substrings. The buffer (16 bytes per boundary of the largest two-byte bucket) is allocated: memory beyond today's
 * sorter, reported in lanes/D2.md. */
typedef struct { uint64_t key; int32_t pos, fin; } KP;
static KP *g_buf;
static void kp_sort(KP *a,int k) {
    while(k>16) {
        uint64_t x=a[0].key,y=a[k/2].key,z=a[k-1].key;
        uint64_t piv=x<y?(y<z?y:(x<z?z:x)):(x<z?x:(y<z?z:y));
        int i=0,j=k-1;
        for(;;) {
            while(a[i].key<piv) i++;
            while(a[j].key>piv) j--;
            if(i>=j) break;
            KP t=a[i]; a[i]=a[j]; a[j]=t;
            i++; j--;
        }
        int left=j+1;
        if(left<k-left) { kp_sort(a,left); a+=left; k-=left; }
        else { kp_sort(a+left,k-left); k=left; }
    }
    for(int i=1;i<k;i++) {
        KP v=a[i];
        int j=i;
        for(;j>0 && a[j-1].key>v.key;j--) a[j]=a[j-1];
        a[j]=v;
    }
}
/* b: k free pairs; a run [t, u) of equal keys is sorted deeper with b + t as its buffer, which holds only that run's
 * pairs (no longer needed), so the pairs of the later runs stay intact */
static void csort(int32_t *a,int k,int d,KP *b) {
    if(g_depth && d>=g_depth) return;
    if(k<=16) { if(k>1) isort(a,k,d); return; }
    for(int t=0;t<k;t++) {
        if(t+16<k) __builtin_prefetch(g_T+a[t+16]+d);
        int f;
        b[t].key=lkey(g_T,g_n,a[t],d,blen(a[t]),&f);
        b[t].pos=a[t];
        b[t].fin=f;
    }
    kp_sort(b,k);
    for(int t=0;t<k;t++) a[t]=b[t].pos;
    int t=0;
    while(t<k) {
        uint64_t key=b[t].key;
        int u=t+1;
        while(u<k && b[u].key==key) u++;
        if(u-t>1 && !b[t].fin) csort(a+t,u-t,d+6,b+t);
        t=u;
    }
}

/* r6l_sa: the suffix array of T[0..n) into order[0..n), one thread; 0 on success. */
static int r6l_sa(const uint8_t *T,int32_t *order,int n) {
    if(n<=1) { if(n) order[0]=0; return 0; }
    Level s=(Level){.bytes=T,.n=n,.alphabet=256};
    size_t words=((size_t)n+63)/64;
    lvl_alloc(&s,words);
    int32_t *bk=calloc(65537,sizeof *bk);
    int result=-2;
    if(!s.types || !s.lms || !s.count || !bk) goto done;
    s.cursor=s.count+s.alphabet;
    g_c0=cycles();
    classify_bytes(&s,words);
    int m=0;
    for(size_t w=0;w<words;w++) {
        uint64_t before=(s.types[w]<<1)|(w?s.types[w-1]>>63:1);
        s.lms[w]=s.types[w]&~before;
        m+=__builtin_popcountll(s.lms[w]);
    }
    g_m=m;
    int32_t lc[256];
    memset(lc,0,sizeof lc);
    if(m>1) {
        /* 2. two-byte buckets, boundaries in text order inside each; lengths into order[m + i/2] */
        g_len=order+m; g_T=T; g_n=n;
        for(size_t w=0;w<words;w++) for(uint64_t b=s.lms[w];b;b&=b-1) {
            int i=(int)(w<<6)+__builtin_ctzll(b);
            bk[(T[i]<<8|T[i+1])+1]++;
        }
        for(int c=0;c<65536;c++) { lc[c>>8]+=bk[c+1]; bk[c+1]+=bk[c]; }
        for(size_t w=0;w<words;w++) for(uint64_t b=s.lms[w];b;b&=b-1) {
            int i=(int)(w<<6)+__builtin_ctzll(b);
            order[m+i/2]=g_depth?0:sublen(&s,i,words);
            order[bk[T[i]<<8|T[i+1]]++]=i;
        }
        /* 3. multikey quicksort per bucket from offset 2 (bk[c] is now the end of bucket c) */
        uint64_t c0=cycles();
        int lo=0;
        if(g_cache) {
            int maxb=0;
            for(int c=0;c<65536;c++) { int sz=bk[c]-(c?bk[c-1]:0); if(sz>maxb) maxb=sz; }
            g_buf=malloc((size_t)(maxb>0?maxb:1)*sizeof *g_buf);
            if(!g_buf) goto done;
            g_bufbytes=(size_t)maxb*sizeof *g_buf;
            for(int c=0;c<65536;c++) { int hi=bk[c]; if(hi-lo>1) csort(order+lo,hi-lo,2,g_buf); lo=hi; }
            free(g_buf);
            g_buf=NULL;
        } else
        for(int c=0;c<65536;c++) { int hi=bk[c]; if(hi-lo>1) mkqs(order+lo,hi-lo,2); lo=hi; }
        g_stage[1]+=cycles()-c0;
        g_stage[0]+=c0-g_c0;
        if(g_depth) { result=0; goto done; }
        uint64_t c2=cycles();
        /* ===== from here: sort_level()'s code after the compaction (wide = 0, no team), unchanged ===== */
        int classes=0,prev=0,prevlen=0;
        uint64_t hw=0;
        for(int j=0;j<m;j++) {
            if(j+H_PFN<m) { int z=order[j+H_PFN]; pf_sym(&s,z,0); prefetch_w(order,m+z/2); }
            int y=order[j],len=sublen(&s,y,words);
            int nc=!j || newclass(&s,prev,prevlen,y,len,0);
            classes+=nc;
            hw|=(uint64_t)nc<<(j&63);
            if((j&63)==63) { s.types[j>>6]=hw; hw=0; }
            order[m+y/2]=classes-1;
            prev=y; prevlen=len;
        }
        if(m&63) s.types[(m-1)>>6]=hw;
        if(classes<m) {
            int32_t *ids=order+n-m;
            int k=m;
            for(size_t w=words;w--;) for(uint64_t b=s.lms[w];b;) {
                int bit=63-__builtin_clzll(b);
                b^=(uint64_t)1<<bit;
                int i=(int)(w<<6)+bit;
                ids[--k]=order[m+i/2];
            }
            int32_t *csp;
            size_t cns;
            lvl_child_spare(&s,order,n,m,&csp,&cns);
            int rc=try_ls(ids,m,classes,order,n,s.spare,s.nspare);
            if(rc) rc=sort_ids((Level){.ids=ids,.n=m,.alphabet=classes,.spare=csp,.nspare=cns,.heads=s.types},order);
            if(rc) { result=rc; goto done; }
            for(size_t w=0;w<words;w++) for(uint64_t b=s.lms[w];b;b&=b-1)
                ids[k++]=(int)(w<<6)+__builtin_ctzll(b);
            for(int j=0;j<m;j++) {
                if(j+H_PFN<m) __builtin_prefetch(&ids[order[j+H_PFN]]);
                order[j]=ids[order[j]];
            }
        }
        uint64_t c3=cycles();
        g_stage[2]+=c3-c2;
        /* the counts of the byte level (classify_bytes() wrote them) for the seeding and the final induction */
        int src=m,top=n;
        for(int c=256;c--;) {
            int L=lc[c];
            src-=L;
            if(L && top-L!=src) memmove(order+top-L,order+src,(size_t)L*sizeof *order);
            top-=s.count[c];
            memset(order+top,0xff,(size_t)(s.count[c]-L)*sizeof *order);
        }
        induce(&s,order,0,P_FIND_L,0,1);
        g_stage[3]+=cycles()-c3;
    } else {
        /* at most one boundary: today's path (seed, one induction, cleaned) */
        memset(order,0xff,(size_t)n*sizeof *order);
        buckets(&s,1);
        for(size_t w=words;w--;) for(uint64_t b=s.lms[w];b;) {
            int bit=63-__builtin_clzll(b);
            b^=(uint64_t)1<<bit;
            int i=(int)(w<<6)+bit;
            order[--s.cursor[T[i]]]=i;
        }
        induce(&s,order,0,P_IND_L,0,1);
    }
    result=0;
done:
    free(bk);
    lvl_free(&s);
    return result;
}

/* ---- harness ---- */
static uint64_t rng=88172645463325252ull;
static uint64_t next(void) { rng^=rng<<13; rng^=rng>>7; rng^=rng<<17; return rng; }
/* lane V's generator (probes-v/vab.c gen(), copied) */
static void gen(uint8_t *x,int n,int kind) {
    switch(kind) {
        case 0: { if(n<1) return; x[0]='a'; int len=1; if(n>1) { x[1]='b'; len=2; } int pl=1;
            while(len<n) { int add=pl<n-len?pl:n-len; memcpy(x+len,x,(size_t)add); pl=len; len+=add; } break; }
        case 1: for(int i=0;i<n;i++) x[i]=(uint8_t)('a'+(__builtin_popcount((unsigned)i)&1)); break;
        case 2: for(int i=0;i<n;i++) { uint64_t r=next(); x[i]=(uint8_t)(i&&(r&63)?x[i-1]:(r>>8)%3); } break;
        case 3: for(int i=0;i<n;i++) x[i]=(uint8_t)(i&1?'b':'a'); break;
        case 4: for(int i=0;i<n;i++) x[i]=(uint8_t)((i/97)&255); break;
        case 5: for(int i=0;i<n;i++) x[i]=(uint8_t)(i%7); break;
        case 6: for(int i=0;i<n;i++) x[i]=(uint8_t)(next()&3); break;
        case 7: for(int i=0;i<n;i++) x[i]=(uint8_t)next(); break;
        case 8: for(int i=0;i<n;i++) x[i]=(uint8_t)(i<n/2?(next()&3):x[i-n/2]); break;
        case 9: memset(x,0,(size_t)n); break;
        case 10: for(int i=0;i<n;i++) x[i]=(uint8_t)((7*i)%256); break;
        case 11: for(int i=0;i<n;i++) { if(!i) { x[0]='a'; continue; } x[i]=(uint8_t)(i%1000==0?'b':'a'); } break; /* a^999 b ... */
        default: for(int i=0;i<n;i++) { uint64_t r=next(); x[i]=(uint8_t)(r%5?"etaoin shrdlu"[(r>>8)%13]:(r>>16)); } break;
    }
}
enum { KINDS=13 };
static const char *const KNAME[KINDS]={"fibonacci","thue-morse","runs","ab^n","256-runs","period7","rand4","rand256",
                                       "half-repeat","all-equal","7i","a^999b","text-like"};
static int32_t *A,*B;
static long checks;
static void one(const uint8_t *x,int n,const char *what) {
    int ra=b4_sa(x,A,n,1),rb=r6l_sa(x,B,n);
    if(ra!=rb || (!ra && memcmp(A,B,(size_t)n*4))) { printf("DIFFERENT SA %s n=%d rc=%d/%d\n",what,n,ra,rb); exit(1); }
    checks++;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec*1e-9; }
static double tot[2][2];
static void timeit(const uint8_t *x,int n,int reps,const char *name) {
    double bw[2]={1e30,1e30},bc[2]={1e30,1e30};
    memset(g_stage,0,sizeof g_stage);
    for(int r=0;r<reps;r++) for(int k=0;k<2;k++) {
        int v=(r&1)?1-k:k; /* order alternates every repetition */
        double t0=now(); uint64_t c0=cycles();
        int rc=v?r6l_sa(x,B,n):b4_sa(x,A,n,1);
        uint64_t c1=cycles(); double t=now()-t0;
        if(rc) { printf("rc %d\n",rc); exit(3); }
        if(t<bw[v]) bw[v]=t;
        if((double)(c1-c0)<bc[v]) bc[v]=(double)(c1-c0);
    }
    if(!g_depth && memcmp(A,B,(size_t)n*4)) { printf("DIFFERENT %s\n",name); exit(1); }
    printf("%-36s n=%9d today %7.2f c/B %6.2f ns/B  probe %7.2f c/B %6.2f ns/B  ratio(cyc) %.3f  probe stages "
           "(mean c/B) prep %.2f sort %.2f names %.2f final %.2f  key buffer %.1f MiB  boundaries/n %.3f\n",name,n,bc[0]/n,bw[0]*1e9/n,bc[1]/n,bw[1]*1e9/n,
           bc[1]/bc[0],(double)g_stage[0]/reps/n,(double)g_stage[1]/reps/n,(double)g_stage[2]/reps/n,(double)g_stage[3]/reps/n,(double)g_bufbytes/1048576.0,(double)g_m/n);
    fflush(stdout);
    tot[0][0]+=bc[0]; tot[0][1]+=bc[1]; tot[1][0]+=bw[0]; tot[1][1]+=bw[1];
}
int main(int argc,char **argv) {
    if(argc<3) return 2;
    g_cache=getenv("R6L_CACHE") && atoi(getenv("R6L_CACHE"));
    g_depth=getenv("R6L_SUFFIX")?atoi(getenv("R6L_SUFFIX")):0;
    if(g_depth && !strcmp(argv[1],"check")) { fprintf(stderr,"suffix mode is a timing bound only\n"); return 2; }
    size_t cap=(size_t)32<<20;
    uint8_t *x=malloc(cap);
    A=malloc(cap*4+64); B=malloc(cap*4+64);
    if(!x || !A || !B) return 2;
    if(!strcmp(argv[1],"time") || !strcmp(argv[1],"timegen")) {
        int reps=atoi(argv[2]);
        if(!strcmp(argv[1],"timegen")) {
            int n=argc>3?atoi(argv[3]):(int)cap;
            if((size_t)n>cap) n=(int)cap;
            for(int kind=0;kind<KINDS;kind++) { gen(x,n,kind); timeit(x,n,reps,KNAME[kind]); }
        } else for(int f=3;f<argc;f++) {
            FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
            int n=(int)fread(x,1,cap,fp); fclose(fp);
            const char *b=strrchr(argv[f],'/');
            timeit(x,n,reps,b?b+1:argv[f]);
        }
        printf("TOTAL today %.0f Mc probe %.0f Mc ratio(cyc) %.3f; wall today %.3f s probe %.3f s ratio %.3f\n",
               tot[0][0]/1e6,tot[0][1]/1e6,tot[0][1]/tot[0][0],tot[1][0],tot[1][1],tot[1][1]/tot[1][0]);
        return 0;
    }
    for(int f=2;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb"); if(!fp) return 2;
        int n=(int)fread(x,1,cap,fp); fclose(fp);
        one(x,n,argv[f]);
        int cuts[3]={n/3,n/2+1,n>(1<<20)?(1<<20)+5:n/5};
        for(int k=0;k<3;k++) one(x+(n-cuts[k])/2,cuts[k],argv[f]);
        printf("file %s: %ld checks\n",argv[f],checks); fflush(stdout);
    }
    int sizes[]={0,1,2,3,5,17,64,100,255,1000,4097,65535,65536,65537,262143,262144,262145,300000,(1<<20)+3,3000001,
                 (8<<20)+1};
    for(size_t si=0;si<sizeof sizes/sizeof *sizes;si++) {
        int n=sizes[si];
        for(int kind=0;kind<KINDS;kind++) {
            gen(x,n,kind);
            char what[64]; snprintf(what,sizeof what,"gen %s",KNAME[kind]);
            one(x,n,what);
        }
    }
    printf("R6L PASS %ld checks\n",checks);
    return 0;
}
