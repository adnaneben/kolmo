/* SPDX-License-Identifier: Apache-2.0
 * Adapted from the phase4b allocation probe. Count the actual request,
 * excluding the probe prefix. Force both concurrent calls to have a live
 * allocation before either can continue. */
#include "probe.h"
#include <assert.h>
#include <pthread.h>
#include <stddef.h>
#include <stdatomic.h>
#include <string.h>

typedef union { max_align_t align; size_t bytes; } Header;
static atomic_size_t live,peak,calls;
static size_t fail;
static int pair,arrived;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t both=PTHREAD_COND_INITIALIZER;

void *trace_malloc(size_t n) {
    size_t at=atomic_fetch_add(&calls,1)+1;
    if(at==fail || n>SIZE_MAX-sizeof(Header)) return NULL;
    Header *h=malloc(sizeof(Header)+n);
    if(!h) return NULL;
    h->bytes=n;
    size_t total=atomic_fetch_add(&live,n)+n,old=atomic_load(&peak);
    while(total>old && !atomic_compare_exchange_weak(&peak,&old,total)) {}
    if(pair && at<=2) {
        pthread_mutex_lock(&lock);
        arrived++;
        pthread_cond_broadcast(&both);
        while(arrived!=2) pthread_cond_wait(&both,&lock);
        pthread_mutex_unlock(&lock);
    }
    return h+1;
}
void *trace_calloc(size_t count,size_t width) {
    if(width && count>SIZE_MAX/width) return NULL;
    void *p=trace_malloc(count*width);
    if(p) memset(p,0,count*width);
    return p;
}
void trace_free(void *ptr) {
    if(!ptr) return;
    Header *h=(Header *)ptr-1;
    assert(atomic_fetch_sub(&live,h->bytes)>=h->bytes);
    free(h);
}
void begin_trace(size_t fail_at,int meet) {
    assert(live==0);
    peak=calls=0;
    fail=fail_at;
    pair=meet;
    arrived=0;
}
Usage end_trace(size_t bound) {
    assert(live==0 && peak<=bound && (!pair || arrived==2));
    return (Usage){peak,calls};
}
