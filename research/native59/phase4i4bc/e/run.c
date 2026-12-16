// SPDX-License-Identifier: Apache-2.0
// The output represents KLZH2 payload operations. No frame or timing API.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "klz.h"
#include "vectors.h"
#include "grant.h"
#ifdef NDEBUG
#error Keep assertions enabled
#endif
enum { GUARD=32, STACK=2*1024*1024, EXTRA=65536, WORKERS=10, STAGE=4*1024*1024 };
typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    unsigned reached, n;
} Step;
typedef struct {
    size_t cap, live, max, total, at;
    int requests, deny, mark, chosen;
    const char *site;
    Step *hold;
} Trace;
static _Thread_local Trace *active;
typedef union {
    struct { Trace *owner; size_t size; } a;
    max_align_t alignment;
} Header;
static void barrier(Step *s) {
    assert(!pthread_mutex_lock(&s->mu));
    assert(++s->reached<=s->n);
    if(s->reached==s->n) assert(!pthread_cond_broadcast(&s->cv));
    while(s->reached<s->n) assert(!pthread_cond_wait(&s->cv,&s->mu));
    assert(!pthread_mutex_unlock(&s->mu));
}
void e_choice(void) { active->chosen++; }
void *e_alloc(size_t n,size_t width,int zero,const char *site) {
    Trace *t=active;
    assert(t && width && n<=(SIZE_MAX-sizeof(Header))/width);
    size_t size=n*width;
    t->total+=size;
    if(++t->requests==t->deny){ t->site=site; return NULL; }
    assert(t->cap>=t->live && size<=t->cap-t->live);
    Header *h=malloc(sizeof(Header)+size);
    assert(h);
    h->a.owner=t; h->a.size=size;
    t->live+=size;
    if(t->max<t->live) t->max=t->live;
    if(zero) memset(h+1,0,size);
    if(t->hold && t->requests==t->mark) {
        t->at=t->live;
        barrier(t->hold);
    }
    return h+1;
}
void e_drop(void *ptr) {
    if(!ptr) return;
    Header *h=(Header *)ptr-1;
    Trace *t=h->a.owner;
    assert(t && t->live>=h->a.size);
    t->live-=h->a.size;
    free(h);
}

typedef struct { uint8_t *data; size_t n; } Mem;
static Mem box(size_t n){
    uint8_t *p=malloc(n+2*GUARD);
    assert(p); memset(p,0xa6,n+2*GUARD);
    return (Mem){p+GUARD,n};
}
static void drop(Mem b) {
    uint8_t *p=b.data-GUARD;
    for(size_t i=0;i<GUARD;i++) assert(p[i]==0xa6 && b.data[b.n+i]==0xa6);
    free(p);
}
static void fixture(unsigned id,const uint8_t *p,size_t n) {
    char path[40];
    snprintf(path,sizeof path,"%02u.bin",id);
    FILE *f=fopen(path,"wb"); assert(f);
    assert(fwrite(p,1,n,f)==n);
    assert(!fclose(f));
}
static void dump(const Trace *t){
    printf(",%d,%zu,%zu,%zu,%d",t->requests,t->total,t->max,t->live,t->chosen);
}
static void *sequence(void *arg) {
    Trace *t=arg;
    active=t;
    for(unsigned i=0;i<EV;i++){
        *t=(Trace){.cap=STAGE,.live=t->live,.max=t->live};
        size_t n=vec[i].n;
        int sub=vec[i].sub;
        Mem raw=box(n),frame=box(kolmo_klzh_bound(n)),rest=box(n);
        make_vector(i,raw.data);
        size_t z=kolmo_klzh2_compress(raw.data,n,frame.data,frame.n,sub);
        assert(t->chosen==(SLAB && n<=65536));
        assert(z<n && t->live<=t->max);
        printf("serial,%u,%zu,%d,%zu",i,n,sub,z); dump(t);
        fixture(i,frame.data,z);
        *t=(Trace){.cap=STAGE,.live=t->live,.max=t->live};
        if(z) {
            assert(!kolmo_klzh2_decompress(frame.data,z,rest.data,n));
            assert(!memcmp(raw.data,rest.data,n));
        }
        make_vector(i,rest.data);
        assert(!memcmp(raw.data,rest.data,n));
        dump(t); putchar('\n');
        drop(raw); drop(rest); drop(frame);
    }
    return NULL;
}

typedef struct {
    Trace t;
    int reading;
    size_t z;
    const uint8_t *wire;
    int success;
} Worker;
static size_t bound(int reading){
    size_t n=vec[WIT].n;
    if(reading)return n+32+3*(n/3+1)+1;
    // Independent cold worker. Includes two extra 32-bit heads for cache-growth failure.
    size_t s=(n/3+2)*12, hash=((1u<<17)+(1u<<16))*(SLAB?2:4);
    size_t tls=(!SLAB && CACHED)?hash+64:0;
    size_t ns=n/3+1, huf=132096, rans=ns+ns/8+800 + 16*(ns/8+2);
    size_t streams=n+16+3*(ns+1)+12*ns+64+(n+80)+(huf>rans?huf:rans);
    return s+tls+(hash>streams?hash:streams);
}
static void *single(void *arg){
    Worker *w=arg;
    active=&w->t;
    size_t n=vec[WIT].n;
    Mem a=box(n),b=box(kolmo_klzh_bound(n));
    if(w->reading){
        memcpy(b.data,w->wire,w->z);
        int rc=kolmo_klzh2_decompress(b.data,w->z,a.data,n);
        w->success=(rc==0);
        assert(!memcmp(b.data,w->wire,w->z));
        make_vector(WIT,b.data);
        if(!rc) assert(!memcmp(a.data,b.data,n));
    } else {
        make_vector(WIT,a.data);
        size_t z=kolmo_klzh2_compress(a.data,n,b.data,b.n,vec[WIT].sub);
        w->success=(z>0);
        if(z) assert(z==w->z && !memcmp(b.data,w->wire,z));
        make_vector(WIT,b.data);
        assert(!memcmp(a.data,b.data,n));
    }
    assert(w->t.chosen==(!w->reading && SLAB && w->t.deny!=1));
    assert(w->success || (w->t.deny && w->t.site));
    drop(a);drop(b);
    return NULL;
}
static void cohort(unsigned n,unsigned readers,const uint8_t *wire,size_t z,pthread_attr_t *attr){
    Worker w[WORKERS]={0};
    pthread_t threads[WORKERS];
    Step step={PTHREAD_MUTEX_INITIALIZER,PTHREAD_COND_INITIALIZER,0,n};
    size_t raw=vec[WIT].n;
    size_t each=STACK+EXTRA+raw+kolmo_klzh_bound(raw)+4*GUARD;
    size_t cap=EXTRA;
    for(unsigned j=0;j<n;j++){
        int reading=j<readers;
        w[j].reading=reading; w[j].wire=wire; w[j].z=z;
        w[j].t=(Trace){.cap=bound(reading),.mark=(reading||SLAB)?2:4,.hold=&step};
        cap+=each+w[j].t.cap;
    }
    Pool p={cap-1,0}; Ticket batch={0};
    assert(!take(&p,cap,&batch) && p.held==0);
    p.cap=cap;
    assert(take(&p,cap,&batch)); assert(give(&batch)); // pre-dispatch cancel
    assert(take(&p,cap,&batch));
    Ticket extra={0}; assert(!take(&p,1,&extra));
    for(unsigned j=0;j<n;j++) assert(!pthread_create(&threads[j],attr,single,w+j));
    size_t live=0,high=0,count=0,bytes=0;
    for(unsigned j=0;j<n;j++){
        assert(!pthread_join(threads[j],NULL));
        Trace *t=&w[j].t;
        assert(w[j].success && t->at && !t->live && t->at<=t->max && t->max<=t->cap);
        assert(p.held==cap);
        live+=t->at; high+=t->max; count+=t->requests; bytes+=t->total;
    }
    assert(step.reached==n);
    assert(give(&batch) && !p.held && !give(&batch));
    assert(!pthread_cond_destroy(&step.cv));
    assert(!pthread_mutex_destroy(&step.mu));
    printf("group,%u,%u,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n",n,readers,cap,cap-1,live,high,count,bytes,(size_t)p.held);
}
static void faults(int reading,const uint8_t *wire,size_t z){
    int attempts=0;
    for(int deny=0;deny<=attempts;deny++){
        Worker w={.t={.cap=bound(reading),.deny=deny},.reading=reading,.wire=wire,.z=z};
        single(&w);
        if(!deny){
            attempts=w.t.requests; assert(attempts>0 && attempts<=27 && !w.t.live);
            continue;
        }
        assert(w.t.site && !w.t.live);
        Worker again={.t={.cap=bound(reading)},.reading=reading,.wire=wire,.z=z};
        single(&again);
        assert(again.success && !again.t.live && again.t.requests==attempts);
        printf("deny,%d,%d,%d,%s,%d,%zu,%d\n",reading,deny,attempts,w.t.site,w.success,w.t.max,again.success);
    }
}
int main(int argc,char **argv){
    setbuf(stdout,NULL);
    assert(argc==3);
    pthread_attr_t attr;
    assert(!pthread_attr_init(&attr));
    assert(!pthread_attr_setstacksize(&attr,STACK));
    if(!strcmp(argv[1],"serial") || !strcmp(argv[1],"both")){
        Trace t={0};
        pthread_t thread;
        assert(!pthread_create(&thread,&attr,sequence,&t));
        assert(!pthread_join(thread,NULL) && t.live==0);
    }
    if(strcmp(argv[1],"serial")){
        size_t n=vec[WIT].n;
        Mem buf=box(n);
        FILE *f=fopen(argv[2],"rb");assert(f);
        size_t z=fread(buf.data,1,n,f);
        assert(z && z<n && feof(f) && !ferror(f) && !fclose(f));
        unsigned teams[]={1,2,4,10};
        for(unsigned k=0;strcmp(argv[1],"faults") && k<4;k++){
            unsigned m=teams[k];
            cohort(m,0,buf.data,z,&attr);
            cohort(m,m,buf.data,z,&attr);
            if(m>1)cohort(m,m/2,buf.data,z,&attr);
        }
        if(SLAB && (!strcmp(argv[1],"both") || !strcmp(argv[1],"faults"))){faults(0,buf.data,z);faults(1,buf.data,z);}
        drop(buf);
    }
    assert(!pthread_attr_destroy(&attr));
    return 0;
}
