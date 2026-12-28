/* SPDX-License-Identifier: Apache-2.0
 * tls.c: verify:R10-review's check of the claim "no new allocation" for lane SC's _Thread_local pointers
 * (CLAUDE 2026-12-27 (verify:R10-review), new file, test only, not Codex code). Darwin implements C11 thread-local
 * variables as thread-local variables whose block dyld sets up on a thread's first access. This prints the default
 * malloc zone's block count and bytes in use before and after the main thread's first access (as frame.c's sc_enc
 * is first touched inside b4_pack_crc()) and after a second thread's first access. */
#include <pthread.h>
#include <stdio.h>
#if defined(__APPLE__)
#include <malloc/malloc.h>
#endif
static _Thread_local void *volatile tl_ptr; /* as frame.c's sc_enc / sc_dec */
static void stats(const char *what) {
#if defined(__APPLE__)
    malloc_statistics_t s;
    malloc_zone_statistics(NULL, &s);
    printf("%s blocks=%u bytes=%zu; ", what, s.blocks_in_use, s.size_in_use);
#else
    printf("%s (no malloc_zone_statistics); ", what);
#endif
}
static void *thr(void *p) { (void)p; stats("thread-before"); tl_ptr = &p; stats("thread-after"); tl_ptr = NULL; return NULL; }
int main(void) {
    stats("before");
    stats("before-again");
    tl_ptr = (void *)&tl_ptr;
    stats("after-first-access");
    tl_ptr = NULL;
    pthread_t t;
    pthread_create(&t, NULL, thr, NULL);
    pthread_join(t, NULL);
    printf("\n");
    return 0;
}
