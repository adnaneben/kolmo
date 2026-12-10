/* Large working arrays of the block-sorting pipeline (the suffix array of the forward BWT, the PSI array of the
   inverse) and of KLZMA's match finder (the binary tree or chain). Copyright 2026 Adnane Aqartit
   and contributors. Apache-2.0.
   On Linux they are mapped anonymously and marked for transparent huge pages (MADV_HUGEPAGE: Ubuntu's and most
   distributions' default THP policy is "madvise", so without the hint they get 4 KiB pages). Both arrays are walked
   at random (induced sorting, the inverse's chains), and with 4 KiB pages most of those accesses also miss the TLB:
   2 MiB pages made the inverse BWT 1.3-1.4x and the suffix sort up to 1.15x faster on 100 MB blocks
   (benchmark/w4/bwt/RESULTS.md). On macOS, KLZMA's tree or chain and the per-thread scratch buffers of 32 MiB or
   more are mapped too (kolmo_big_alloc2), the BWT arrays are not (see kolmo_big_mapped_x). Small arrays and
   other systems use malloc. Contents never depend on the path. */
#ifndef KOLMO_ALGO_BIGMEM_H
#define KOLMO_ALGO_BIGMEM_H
#include <pthread.h>
#include <stddef.h>
#include <stdlib.h>
#if defined(__linux__) || defined(__APPLE__)
#include <sys/mman.h>
#endif
#define KOLMO_BIG_MIN ((size_t)4 << 20)     /* below this, malloc: a huge page would not pay for the system calls */
/* macOS maps only arrays of 32 MiB or more: below that malloc reuses its own pages across blocks and calls, and mapping
 * them raised peak memory on small inputs (xml -9: 58 -> 73 MiB at 4 MiB) instead of lowering it */
#define KOLMO_BIG_MIN_APPLE ((size_t)32 << 20)
/* KOLMO_NO_HUGEPAGE=1 (read once per process) keeps malloc for every size: the A/B switch of the benchmarks. */
/* apple: also map on macOS (arrays of KOLMO_BIG_MIN_APPLE or more). The BWT arrays keep malloc there: mapping them
 * raised a single large block's peak (dickens -U -T 1: 376 -> 412 MiB), while KLZMA's tree, whose size follows the
 * block, and the scratch buffers stacked in malloc's cache across blocks of different sizes (mozilla -9 -T 1: 514 MiB). */
#if (defined(__linux__) || defined(__APPLE__)) && defined(MAP_ANONYMOUS)
/* KOLMO_NO_HUGEPAGE is read once per process under pthread_once: block workers reach this on their first buffers at the
 * same time, and an unsynchronised cache of the setting was a data race (review on #140). */
static pthread_once_t kolmo_big_once __attribute__((unused)) = PTHREAD_ONCE_INIT;
static int kolmo_big_off __attribute__((unused));
static inline void kolmo_big_init(void) { const char *e = getenv("KOLMO_NO_HUGEPAGE"); kolmo_big_off = e && *e && *e != '0'; }
#endif
static inline int kolmo_big_mapped_x(size_t n, int apple) {
#if (defined(__linux__) || defined(__APPLE__)) && defined(MAP_ANONYMOUS)
    pthread_once(&kolmo_big_once, kolmo_big_init);
    const int off = kolmo_big_off;
#if defined(__APPLE__)
    return apple && n >= KOLMO_BIG_MIN_APPLE && !off;
#else
    (void)apple; return n >= KOLMO_BIG_MIN && !off;
#endif
#else
    (void)n; (void)apple; return 0;
#endif
}
static inline void *kolmo_big_alloc_x(size_t n, int apple) {
#if (defined(__linux__) || defined(__APPLE__)) && defined(MAP_ANONYMOUS)
    if (kolmo_big_mapped_x(n, apple)) {
        void *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) return NULL;
#ifdef MADV_HUGEPAGE
        madvise(p, n, MADV_HUGEPAGE);
#endif
        return p;
    }
#endif
    return malloc(n ? n : 1);
}
/* n and apple must be those given to kolmo_big_alloc_x. */
static inline void kolmo_big_free_x(void *p, size_t n, int apple) {
    if (!p) return;
#if (defined(__linux__) || defined(__APPLE__)) && defined(MAP_ANONYMOUS)
    if (kolmo_big_mapped_x(n, apple)) { munmap(p, n); return; }
#endif
    (void)n; (void)apple; free(p);
}
/* the BWT arrays: mapped on Linux only */
static inline void *kolmo_big_alloc(size_t n) { return kolmo_big_alloc_x(n, 0); }
static inline void kolmo_big_free(void *p, size_t n) { kolmo_big_free_x(p, n, 0); }
/* KLZMA's tree or chain and the per-thread scratch buffers: mapped on Linux and (32 MiB and over) on macOS */
static inline void *kolmo_big_alloc2(size_t n) { return kolmo_big_alloc_x(n, 1); }
static inline void kolmo_big_free2(void *p, size_t n) { kolmo_big_free_x(p, n, 1); }
#endif
