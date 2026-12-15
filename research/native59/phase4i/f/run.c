/* SPDX-License-Identifier: Apache-2.0
 * Research harness for Kolmo (Adnane Aqartit and contributors).
 * Build the 4G exact encoder and stock decoder with traced heap requests.
 * Only the verification file, coordinator and test counters are out of pool. */
#include "records.h"
#include <pthread.h>
#include <stdlib.h>
#include "khuf.h"
#include "routes.h"
#include "grant.h"

enum { MAX_T = 10, STACK = 2 << 20, CUSHION = 64 << 10, GUARD = 16 };
typedef struct {
    uint8_t raw[MAX_N + 2*GUARD], frame[MAX_Z + 2*GUARD], read[MAX_N + 2*GUARD];
} Buffers;
typedef struct {
    size_t before, at_gate, peak, after, idle, calls, requests, denied_bytes;
    size_t trials, borrowed, payload, ok, encoded_live, decoded_peak;
    const char *failed_in;
    unsigned step, retry;
} Trial;
typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    unsigned n, generation, waiting;
} Gate;
typedef struct {
    unsigned id, batch, trim, which, ordinal, injected;
    size_t live, calls, allowed;
    Trial results[NSTEPS+1], *row;
    Gate *gate;
    Ticket ticket;
} Job;
typedef struct { Job *owner; size_t size; } Header;
_Static_assert(sizeof(Header) == 16 && sizeof(void *) == 8, "64-bit host");
static _Thread_local Job *me;
static FILE *wire;
static unsigned batch;
int kg_mode = 2;    /* 4G exact + dead literal scratch, immutable */
void f_trim(void);  /* generated alongside the static KLZ table functions */

static void meet(Gate *g) {
    assert(!pthread_mutex_lock(&g->lock));
    unsigned generation = g->generation;
    if (++g->waiting == g->n) {
        g->waiting = 0;
        g->generation++;
        assert(!pthread_cond_broadcast(&g->cond));
    } else while (generation == g->generation)
        assert(!pthread_cond_wait(&g->cond, &g->lock));
    assert(!pthread_mutex_unlock(&g->lock));
}

/* A priori for these three levels, never derived from a trace. The
 * fallback fast pair can coexist with cached tables. A fallback lazy
 * head replaces an absent lazy slot, so count it in the same envelope.
 * This deliberately over-reserves when slots cannot all be full. */
static size_t envelope(int trim) {
    const size_t h = sizeof(Header), pair = (4u << 17) + (4u << 16) + 2*h;
    const size_t lazy = (4u << 18) + h, chain = 4*MAX_N + h;
    const size_t tables = 64+h + lazy + (trim ? 0 : pair);
    const size_t seq = (MAX_N/3 + 2)*12 + h;
    const size_t emit = MAX_N+16 + 3*(MAX_N/3+1) + 12*(MAX_N/3)+64 +
        kolmo_khuf_bound(MAX_N)+64 + KHUF_BLOCK_MAX+1024 + 5*h;
    const size_t decode = MAX_N+32 + 3*(MAX_N/3+1)+1 + 2*h;
    assert(chain < pair && emit < pair && decode < pair);
    return tables + seq + pair;
}

void *f_request(size_t count, size_t bytes, int zero, const char *site) {
    Job *j = me;
    assert(j && count && bytes && bytes <= (SIZE_MAX-sizeof(Header))/count);
    size_t n = count*bytes, total = n+sizeof(Header);
    Trial *r = j->row;
    r->calls++;
    r->requests += n;
    int fail = ++j->calls == j->ordinal;
    int targeted = j->ordinal && r->step == j->which && !r->retry;
    Header *p = NULL;
    if (fail) {
        assert(targeted && !j->injected++);
        r->failed_in = site;
        r->denied_bytes = n;
    } else {
        assert(j->ticket.bytes && total <= j->allowed-j->live);
        p = zero ? calloc(1,total) : malloc(total);
        assert(p);
        *p = (Header){j,total};
        j->live += total;
        if (j->live > r->peak) r->peak = j->live;
        if (r->payload && j->live > r->decoded_peak) r->decoded_peak = j->live;
    }
    /* The healthy peer holds its live sequence array until the fault
     * point, including when that point is in the stock reader. */
    if (fail || (!targeted && r->calls == 1)) {
        r->at_gate = j->live;
        meet(j->gate);
    }
    return p ? p+1 : NULL;
}

void f_release(void *v) {
    if (!v) return;
    Header *p = (Header *)v-1;
    Job *j = p->owner;     /* also valid during a thread-key destructor */
    assert(j->ticket.bytes && p->size <= j->live);
    j->live -= p->size;
    free(p);
}

void kg_note(size_t cap, int reuse) {
    assert(cap <= kolmo_khuf_bound(MAX_N)+64);
    me->row->trials++;
    me->row->borrowed += reuse;
}
static int apart(const uint8_t *p, size_t n, const uint8_t *q, size_t m) {
    uintptr_t a=(uintptr_t)p, b=(uintptr_t)q;
    return a < b ? b-a >= n : a-b >= m;
}
size_t kg_route(const uint8_t *x, size_t n, uint8_t *p, size_t cap, size_t limit) {
    assert(apart(x,n,p,cap));
    return kp_limit(x,n,p,cap,limit);
}

static void save(Record r, uint8_t *x, uint8_t *p, uint8_t *read) {
    flockfile(wire);
    assert(fwrite(&r,sizeof r,1,wire)==1);
    assert(fwrite(x,1,r.n,wire)==r.n);
    assert(fwrite(p,1,r.z,wire)==r.z);
    if (r.ok) assert(fwrite(read,1,r.n,wire)==r.n);
    funlockfile(wire);
}

/* Direct primitive probe outside the concurrent KLZH2 accounting. Probe
 * both orders with no gap, with a one-byte overlap, and with a short
 * disjoint slice. Compare the entire backing slab on each attempt. */
static void ranges(void) {
    uint8_t input[MAX_N], payload[MAX_Z], restored[MAX_N];
    uint8_t buf[MAX_N+MAX_Z+2], expected[sizeof buf];
    for (unsigned k=0;k<NSTEPS;k++) {
        size_t n=steps[k].n;
        generate(input,steps[k],0);
        size_t z=kp_limit(input,n,payload,kolmo_krans_bound(n),SIZE_MAX);
        assert(z && z<=MAX_Z);
        for (int rev=0;rev<=1;rev++) for (int mode=0;mode<=2;mode++) {
            size_t cap=z-(mode==1), overlap=mode==2;
            uint8_t *x=buf+1+(rev ? cap-overlap : 0);
            uint8_t *p=buf+1+(rev ? 0 : n-overlap);
            memset(buf,0xa5,sizeof buf);
            memcpy(x,input,n);
            memcpy(expected,buf,sizeof buf);
            if (!mode) memcpy(expected+(p-buf),payload,z);
            size_t got=kg_tight(x,n,p,cap,SIZE_MAX,0);
            assert(got==(mode==2 ? 0 : mode==1 ? SIZE_MAX : z));
            assert(!memcmp(buf,expected,sizeof buf));
            if (!mode) {
                assert(!kolmo_krans_decompress(p,z,restored,n) && !memcmp(restored,x,n));
                save((Record){0,0,k,n,z,1,0,0,rev},x,p,restored);
            }
        }
    }
}

static void guards(const uint8_t *p,size_t n,size_t extent) {
    for (size_t i=0;i<GUARD;i++) assert(p[i]==0xa5);
    for (size_t i=n+GUARD;i<extent;i++) assert(p[i]==0xa5);
}

static void *work(void *v) {
    background();
    Job *j=me=v;
    Buffers *buffers=malloc(sizeof *buffers);
    assert(buffers);
    uint8_t *x=buffers->raw+GUARD, *p=buffers->frame+GUARD, *read=buffers->read+GUARD;
    unsigned attempt=0;
    for (unsigned s=0;s<NSTEPS;s++) {
        unsigned extra=s==j->which;
        for (unsigned retry=0;retry<=extra;retry++) {
            Trial *r=j->row=&j->results[attempt];
            r->step=s;
            r->retry=retry;
            r->before=r->peak=j->live;
            size_t n=steps[s].n, cap=kolmo_klzh_bound(n);
            assert(cap<=MAX_Z && n<=MAX_N);
            memset(buffers,0xa5,sizeof *buffers);
            generate(x,steps[s],j->id);
            r->payload=kolmo_klzh2_compress(x,n,p,cap,steps[s].level);
            assert(r->payload<=cap);
            r->encoded_live=j->live;
            if (r->payload) {
                r->ok=!kolmo_klzh2_decompress(p,r->payload,read,n);
                assert(r->ok || r->failed_in);
                if (r->ok) assert(!memcmp(read,x,n));
            }
            guards(buffers->raw,n,sizeof buffers->raw);
            guards(buffers->frame,cap,sizeof buffers->frame);
            guards(buffers->read,n,sizeof buffers->read);
            assert(r->encoded_live==j->live);
            assert((r->failed_in!=NULL)==(j->ordinal && extra && !retry));
            save((Record){1,j->id,s,n,r->payload,r->ok,r->denied_bytes,j->batch,attempt},x,p,read);
            r->after=j->live;
            if (j->trim) f_trim();
            r->idle=j->live;
            assert(!j->trim || !r->idle);
            meet(j->gate);
            attempt++;
        }
    }
    assert(j->injected==!!j->ordinal);
    free(buffers);
    return NULL;
}

static FILE *trials;
static void report(Job *j,unsigned attempt) {
    Trial r=j->results[attempt];
    fprintf(trials,"%u,%u,%u,%u,%u,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%s,%zu,%zu,%zu,%zu,%zu\n",
        j->batch,j->id,attempt,r.step,r.retry,r.before,r.at_gate,r.peak,r.after,r.idle,
        r.calls,r.requests,r.denied_bytes,r.failed_in?r.failed_in:"-",r.trials,r.borrowed,
        r.payload,r.ok,r.decoded_peak);
}

/* The coordinator grants full-sequence tickets in index order. The last
 * denied worker is retried only after every admitted thread has joined.
 * Its id and the cap are unchanged. No worker is launched without a ticket. */
static void group(Pool *pool, unsigned total, unsigned first, unsigned count,
                  unsigned trim, unsigned short_cap, unsigned fault, unsigned step,
                  size_t ordinary[NSTEPS]) {
    assert(count && count<=MAX_T && first+count<=total);
    Gate gate={PTHREAD_MUTEX_INITIALIZER,PTHREAD_COND_INITIALIZER,0,0,0};
    Job jobs[MAX_T]={0};
    pthread_t threads[MAX_T];
    size_t allowed=envelope(trim), per=allowed+sizeof(Buffers);
    ++batch;
    for (unsigned q=0;q<count;q++) {
        Job *j=&jobs[q];
        j->batch=batch;
        j->id=first+q;
        j->trim=trim;
        j->gate=&gate;
        j->which=step;
        j->ordinal=q?0:fault;
        j->allowed=allowed;
        if (take(pool,per,&j->ticket)) ++gate.n;
        else assert(q==count-1 && short_cap && !first && !j->ticket.bytes);
    }
    assert(gate.n==count-(short_cap&&!first));
    size_t held=atomic_load(&pool->held);
    assert(held==total*(STACK+CUSHION)+gate.n*per && held<=pool->cap);
    pthread_attr_t attr;
    assert(!pthread_attr_init(&attr));
    assert(!pthread_attr_setstacksize(&attr,STACK));
    for (unsigned q=0;q<gate.n;q++) assert(!pthread_create(&threads[q],&attr,work,&jobs[q]));
    assert(!pthread_attr_destroy(&attr));
    for (unsigned q=0;q<gate.n;q++) {
        Job *j=&jobs[q];
        assert(!pthread_join(threads[q],NULL));
        assert(!j->live && give(&j->ticket));
        for (unsigned a=0;a<NSTEPS+!!fault;a++) {
            report(j,a);
            if (ordinary && !q) ordinary[a]=j->results[a].calls;
        }
    }
    assert(!pthread_cond_destroy(&gate.cond));
    assert(!pthread_mutex_destroy(&gate.lock));
    printf("%u,%u,%u,%u,%u,%u,%u,%u,%llu,%zu,%zu,%zu,%u\n",
           batch,total,trim,short_cap,first,count,gate.n,fault,
           (unsigned long long)pool->cap,held,sizeof(Buffers),allowed,STACK+CUSHION);
}

static void exercise(unsigned n,unsigned trim,unsigned short_cap,unsigned fault,
                     unsigned step,size_t ordinary[NSTEPS]) {
    size_t stacks=n*(STACK+CUSHION);
    Pool pool={.cap=stacks+n*(sizeof(Buffers)+envelope(trim))-short_cap};
    Ticket stack={0};
    assert(take(&pool,stacks,&stack));
    group(&pool,n,0,n,trim,short_cap,fault,step,ordinary);
    assert(atomic_load(&pool.held)==stacks);
    if (short_cap && n>1) group(&pool,n,n-1,1,trim,short_cap,0,NSTEPS,NULL);
    assert(give(&stack) && !atomic_load(&pool.held));
}

int main(void) {
    background();
    wire=fopen("verify.bin","wb");
    trials=fopen("trace.csv","w");
    assert(wire && trials);
    ranges();
    puts("batch,team,trim,short,first,asked,granted,fault,cap,held,buffers_each,codec_each,stack_cushion_each");
    fputs("batch,id,attempt,step,retry,before,gate,peak,after,idle,calls,requested,denied,site,trials,reused,z,ok,decode_peak\n",trials);
    unsigned teams[]={1,2,4,10};
    size_t counts[NSTEPS]={0};
    for (unsigned i=0;i<4;i++) for (unsigned trim=0;trim<2;trim++) {
        unsigned n=teams[i];
        exercise(n,trim,0,0,NSTEPS,n==2 && !trim?counts:NULL);
        exercise(n,trim,1,0,NSTEPS,NULL);
    }
    unsigned ordinal=0;
    for (unsigned s=0;s<NSTEPS;s++) {
        assert(counts[s]);
        for (unsigned k=0;k<counts[s];k++) exercise(2,0,0,++ordinal,s,NULL);
    }
    assert(!fclose(wire) && !fclose(trials));
}
