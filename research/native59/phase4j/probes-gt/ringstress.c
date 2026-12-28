/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-25 (lane GT): copied from claude/p4j-r6fix-verify (verify-r6fix/ringstress.c); the only change is the
 * wait wrapper (rs_timedwait2(): timeouts classified as owed or not, see there); the rest of the text is verify:R6FIX's.
 * CLAUDE 2026-12-25 (verify:R6FIX): new file, test only, not codec code. Stress test of lane R6FIX's prefilter ring
 * (copy.h: pre_ring_wait(), lazy, PRE_SKIP, pre_ring_stop()). Each run builds a seeded input of one kind, runs
 * reduce_step_ring() on a "prefilter" thread that calls pre_ring_stop() when it returns (as frame.c prerun_main()),
 * H helper threads plus the main thread running pre_ring_help() (as frame.c encode(): helpers, then thread 0), joins
 * them, calls pre_ring_free(), and compares return value, state, output and the whole dictionary with reduce_step()
 * (no ring). A watchdog (alarm) aborts a run that does not finish in WATCH seconds (a deadlock or a lost wake-up
 * that is never repaired). pthread_cond_timedwait() is wrapped to count the waits that end by the 1 ms timeout
 * rather than by a broadcast (copy.h's backstop; a timeout is not an error, but many of them would show wake-ups
 * that do not arrive).
 *   ringstress RUNS SEED [MAXN]      exit 1 at the first difference
 * The hash state (a, valid) is compared only when both are valid: with the ring the prefilter may stop rolling the
 * hash (valid = 0), and the resumed step recomputes it (C6: the same value); the resumed results are compared.
 * Kinds: 0 random (no copy), 1 all copy (one random block repeated), 2 copies and literals alternating (4 KiB to
 * 512 KiB stretches), 3 low-entropy text without long repeats, 4 copies of short period (64-300 bytes), 5 copies
 * then random (the prefilter goes lazy, then must wake the helpers), 6 random then copies.
 * Sizes: chunk multiples +- 1, below PRE_CHUNKS chunks, and random up to MAXN (default 4 MiB). Helpers: 0-15. */
#include <pthread.h>
#include <errno.h>
#include <stdatomic.h>
static atomic_ulong rs_waits,rs_timeouts,rs_owed;
static int rs_timedwait2(pthread_cond_t *c,pthread_mutex_t *m,const struct timespec *t,void *gv,unsigned k);
/* CLAUDE 2026-12-25 (lane GT): each timed wait of pre_ring_wait() (whose locals are g and k) is classified. A timeout
 * is OWED (a wake-up that should have come) when, at the timeout, stop is set, or the helper may go on and every
 * reason it had to sleep has been removed by an event that broadcasts: its slot is free (the marking helper
 * broadcasts when slotwait > 0), lazy is clear (the prefilter broadcasts on clearing it when sleepers > 0), and the
 * prefilter was near already when it went to sleep or has reached the wake target (pre_ring_kick()). A timeout that
 * is not owed is a wait that simply lasted longer than 1 ms (a loaded machine). */
#define pthread_cond_timedwait(c,m,t) rs_timedwait2(c,m,t,(void *)g,k)
#include "copy.h"
static int rs_timedwait2(pthread_cond_t *c,pthread_mutex_t *m,const struct timespec *t,void *gv,unsigned k) {
    PreRing *g=(PreRing *)gv;
    int nr0=pre_ring_near(g,k);
    int r=(pthread_cond_timedwait)(c,m,t); /* the function, not the macro */
    atomic_fetch_add(&rs_waits,1);
    if(r==ETIMEDOUT) {
        atomic_fetch_add(&rs_timeouts,1);
        unsigned want=k-PRE_AHEAD+1+PRE_AHEAD/2;
        if(atomic_load(&g->stop) || (pre_ring_slot_free(g,k) && !atomic_load(&g->lazy) && (nr0 || atomic_load(&g->cur)>=want)))
            atomic_fetch_add(&rs_owed,1);
    }
    return r;
}
#undef pthread_cond_timedwait
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
static uint64_t st;
static uint64_t rnd(void) { uint64_t z=(st+=0x9E3779B97F4A7C15ull); z=(z^(z>>30))*0xBF58476D1CE4E5B9ull; z=(z^(z>>27))*0x94D049BB133111EBull; return z^(z>>31); }
static unsigned below(unsigned k) { return k?(unsigned)(rnd()%k):0; }
static void fillrand(uint8_t *p,size_t n) { for(size_t i=0;i<n;i++) p[i]=(uint8_t)rnd(); }
static void make(uint8_t *x,unsigned n,int kind) {
    if(kind==0) { fillrand(x,n); return; }
    if(kind==3) { static const char *w[]={"the ","of ","and ","a ","to ","in ","is ","you ","that ","it ","he ","was ","for ","on ","are "};
        for(unsigned i=0;i<n;) { const char *s=w[below(15)]; while(*s && i<n) x[i++]=(uint8_t)*s++; if(i<n && !below(7)) x[i++]=(uint8_t)('A'+below(26)); }
        return; }
    if(kind==1 || kind==4) { unsigned per=kind==1?65536+below(200000):64+below(237); if(per>n) per=n?n:1;
        fillrand(x,per); for(unsigned i=per;i<n;i++) x[i]=x[i-per]; return; }
    fillrand(x,n);
    if(kind==2) { for(unsigned p=0;p<n;) { unsigned L=4096+below(512u<<10); if(below(2) && p>=70000) { unsigned d=1+below(p-1); if(d<64) d=64;
            for(unsigned i=p;i<p+L && i<n;i++) x[i]=x[i-d]; } p+=L; } return; }
    unsigned h=n/2+below(n/4+1); /* kinds 5 and 6: the copy stretch */
    if(kind==5) { unsigned per=4096+below(60000); for(unsigned i=per;i<h && i<n;i++) x[i]=x[i-per]; }
    else { unsigned per=4096+below(60000); for(unsigned i=h+per;i<n;i++) x[i]=x[i-per]; }
}
typedef struct { PreRing *g; ReduceAt *at; const uint8_t *x; unsigned n; uint8_t *z; uint32_t *dict; unsigned cap,pause; int ret; } Pre;
static void *pre_main(void *a) { Pre *p=a; p->ret=reduce_step_ring(p->at,p->x,p->n,p->z,p->dict,p->cap,p->pause,p->g); pre_ring_stop(p->g); return NULL; }
static void *help_main(void *g) { pre_ring_help((PreRing *)g); return NULL; }
int main(int argc,char **argv) {
    if(argc<3) return 2;
    long runs=atol(argv[1]); st=(uint64_t)atoll(argv[2])*0x2545F4914F6CDD1Dull+1;
    unsigned maxn=argc>3?(unsigned)atol(argv[3]):4u<<20;
    unsigned watch=getenv("WATCH")?(unsigned)atoi(getenv("WATCH")):120;
    uint8_t *x=malloc(maxn+64),*z0=malloc(maxn+64),*z1=malloc(maxn+64);
    uint32_t *d0=malloc(DICT*4),*d1=malloc(DICT*4),*e=malloc((size_t)PRE_CHUNKS*PRE_CHUNK*4);
    long bykind[7]={0},byh[16]={0};
    for(long r=0;r<runs;r++) {
        int kind=(int)below(7);
        unsigned n;
        switch(below(4)) {
            case 0: n=PRE_CHUNK*(1+below(maxn/PRE_CHUNK))+below(3)-1; break;     /* chunk multiple +- 1 */
            case 1: n=below(PRE_CHUNKS*PRE_CHUNK); break;                         /* within the ring's first lap */
            case 2: n=(1u<<18)+below(maxn-(1u<<18)); break;
            default: n=below(maxn);
        }
        if(n>maxn) n=maxn;
        int H=(int)below(16);
        make(x,n,kind);
        unsigned check=n>=(1u<<18)?n/8:UINT32_MAX,cap=n>=40?n*7/8-4:0,pause=below(3)==0 && check<n?check:UINT32_MAX;
        ReduceAt a0={.check=check},a1={.check=check};
        memset(d0,0,DICT*4); memset(d1,0,DICT*4); memset(z1,0x5a,maxn);
        int ret0=reduce_step(&a0,x,n,z0,d0,cap,pause);
        alarm(watch);
        PreRing g; pre_ring_init(&g,x,n,e);
        Pre p={&g,&a1,x,n,z1,d1,cap,pause,0};
        pthread_t pt,th[16]; int nh=0;
        if(pthread_create(&pt,NULL,pre_main,&p)) { fprintf(stderr,"pthread_create\n"); return 2; }
        for(int h=0;h<H;h++) if(!pthread_create(&th[nh],NULL,help_main,&g)) nh++;
        pre_ring_help(&g);                                   /* the encode thread helps too (frame.c encode()) */
        pthread_join(pt,NULL);
        for(int h=0;h<nh;h++) pthread_join(th[h],NULL);
        pre_ring_free(&g);
        alarm(0);
        int same=p.ret==ret0 && a1.i==a0.i && a1.used==a0.used && a1.check==a0.check && (!a0.valid || !a1.valid || a1.a==a0.a) &&
                 !memcmp(d0,d1,DICT*4) && (ret0<0 || !memcmp(z0,z1,a0.used));
        if(!same) { printf("RINGSTRESS DIFFERENT run %ld kind %d n %u H %d pause %u ret %d/%d i %u/%u used %u/%u check %u/%u a %08x/%08x valid %d/%d dict %d out %d\n",
                           r,kind,n,H,pause,p.ret,ret0,a1.i,a0.i,a1.used,a0.used,a1.check,a0.check,a1.a,a0.a,a1.valid,a0.valid,
                           memcmp(d0,d1,DICT*4)!=0,ret0>=0 && memcmp(z0,z1,a0.used)!=0); return 1; }
        /* after a pause, the step resumes without the ring (frame.c encode_column_j()): the final results must agree */
        if(ret0==0) {
            int f0=reduce_step(&a0,x,n,z0,d0,cap,UINT32_MAX),f1=reduce_step(&a1,x,n,z1,d1,cap,UINT32_MAX);
            if(f0!=f1 || a0.i!=a1.i || a0.used!=a1.used || memcmp(d0,d1,DICT*4) || (f0>0 && memcmp(z0,z1,a0.used))) {
                printf("RINGSTRESS DIFFERENT AFTER RESUME run %ld kind %d n %u H %d\n",r,kind,n,H); return 1; }
        }
        bykind[kind]++; byh[H]++;
    }
    printf("RINGSTRESS PASS %ld runs; kinds",runs);
    for(int k=0;k<7;k++) printf(" %ld",bykind[k]);
    printf("; helpers 0-15:");
    for(int h=0;h<16;h++) printf(" %ld",byh[h]);
    printf("; cond waits %lu, ended by the 1 ms timeout %lu, of them owed %lu\n",(unsigned long)rs_waits,(unsigned long)rs_timeouts,(unsigned long)rs_owed);
    return 0;
}
