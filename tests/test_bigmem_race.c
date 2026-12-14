/* bigmem.h's policy (KOLMO_NO_HUGEPAGE, read once per process) under concurrent first use: built with
 * -fsanitize=thread and run as a fresh process, it has 16 threads make their first large and small allocations at
 * the same moment, as block workers do. ThreadSanitizer reports any data race and fails the run. */
#include "../src/algo/bigmem.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
enum { THREADS = 16 };
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER; static int ready, go;
static void *worker(void *arg) {
    (void)arg;
    pthread_mutex_lock(&mu); ready++; pthread_cond_broadcast(&cv); while (!go) pthread_cond_wait(&cv, &mu); pthread_mutex_unlock(&mu);
    const size_t sizes[] = {(size_t)64 << 20, (size_t)40 << 20, (size_t)1 << 20};
    for (int i = 0; i < 3; i++) {
        uint8_t *p = kolmo_big_alloc2(sizes[i]); assert(p); memset(p, i + 1, 4096); kolmo_big_free2(p, sizes[i]);
        uint8_t *q = kolmo_big_alloc(sizes[i]); assert(q); q[0] = 1; kolmo_big_free(q, sizes[i]);
    }
    return NULL;
}
int main(void) {
    pthread_t th[THREADS];
    for (int i = 0; i < THREADS; i++) assert(!pthread_create(&th[i], NULL, worker, NULL));
    pthread_mutex_lock(&mu); while (ready < THREADS) pthread_cond_wait(&cv, &mu); go = 1; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu);
    for (int i = 0; i < THREADS; i++) pthread_join(th[i], NULL);
    puts("BIGMEM FIRST-USE RACE TEST PASSED (16 threads, ThreadSanitizer)");
    return 0;
}
