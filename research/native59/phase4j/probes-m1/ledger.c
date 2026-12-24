/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane M1): copy of probes-t/ledger.c (lane T); added ledger_mmap() and ledger_munmap() at the end
 * (mmap'ed buffers are tracked like allocations; their site is the mmap call).
 * CLAUDE 2026-12-24 (lane T): new file, not Codex code. The encoder memory ledger's recorder (see ledger.h for what
 * it measures and why). macOS only (task_info TASK_VM_INFO, mincore). Measurement build only.
 *
 * Output on stderr at exit (and LEDGER_TRACE=1 adds one line per stage event):
 *   LEDGER peak_fp MiB  maxrss MiB  fp_at_snapshot MiB  stages <stack>
 *   LEDGER site <file:line> resident MiB live MiB count
 *   LEDGER small <bytes of live allocations under 64 KiB>
 *   LEDGER other <fp_at_snapshot - resident of every tracked allocation - small>  (binary, stacks, allocator
 *                metadata, freed pages the allocator still holds)
 * The stage stack is global (exact at one thread only). */
#define LEDGER_IMPL
#include "ledger.h"
#include <mach/mach.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>
#include <time.h>
#include <malloc/malloc.h>

enum { CAP = 1 << 16, SITES = 512, BIG = 64 << 10 };
typedef struct { void *p; size_t n; int site; } Ent;
static Ent tab[CAP];
static const char *sfile[SITES];
static int sline[SITES], nsites;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static uint64_t seen_peak;
static int stack[32], top, cur;
static const char *const names[PS_N] = {"shell","frame","trial","sort","model","trialrun","prefilter","copytrial",
                                        "crc","move","alloc","lane","krans","autocount","exacttrial","trialsort","expand"}; /* lane M1: expand */
/* the saved peak snapshot */
static double snap_res[SITES], snap_live[SITES];
static int snap_cnt[SITES];
static double snap_small, snap_fp, snap_peak, snap_rss;
static char snap_stack[256], snap_what[64];
static int trace = -1;

static void fp(uint64_t *now, uint64_t *peak) {
    task_vm_info_data_t v;
    mach_msg_type_number_t c = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&v, &c) != KERN_SUCCESS) { *now = *peak = 0; return; }
    *now = v.phys_footprint;
    *peak = v.ledger_phys_footprint_peak;
}
static double rss(void) {
    struct rusage u;
    getrusage(RUSAGE_SELF, &u);
    return (double)u.ru_maxrss; /* bytes on macOS */
}
static size_t h(void *p) { return ((uintptr_t)p >> 4) * 0x9E3779B97F4A7C15ull >> 48; }
static int site(const char *f, int l) {
    for (int i = 0; i < nsites; i++) if (sline[i] == l && !strcmp(sfile[i], f)) return i;
    if (nsites == SITES) return SITES - 1;
    sfile[nsites] = f; sline[nsites] = l;
    return nsites++;
}
static void put(void *p, size_t n, int s) {
    if (!p) return;
    size_t i = h(p);
    while (tab[i].p) i = (i + 1) & (CAP - 1);
    tab[i] = (Ent){p, n, s};
}
static void del(void *p) {
    if (!p) return;
    size_t i = h(p);
    while (tab[i].p && tab[i].p != p) i = (i + 1) & (CAP - 1);
    if (!tab[i].p) return;
    tab[i].p = NULL;
    /* re-insert the rest of the cluster (linear probing deletion) */
    for (size_t j = (i + 1) & (CAP - 1); tab[j].p; j = (j + 1) & (CAP - 1)) {
        Ent e = tab[j]; tab[j].p = NULL; put(e.p, e.n, e.site);
    }
}
static size_t resident(void *p, size_t n) {
    size_t pg = (size_t)getpagesize();
    uintptr_t a = (uintptr_t)p & ~(uintptr_t)(pg - 1), e = ((uintptr_t)p + n + pg - 1) & ~(uintptr_t)(pg - 1);
    size_t np = (e - a) / pg, r = 0;
    char *vec = (malloc)(np ? np : 1);
    if (!vec) return 0;
    if (mincore((void *)a, e - a, vec)) { (free)(vec); return 0; }
    for (size_t k = 0; k < np; k++) r += vec[k] & 1;
    (free)(vec);
    r *= pg;
    return r > n + pg ? n : r;
}
static void stackstr(char *s, size_t cap) {
    size_t at = 0;
    s[0] = 0;
    for (int i = 1; i <= top && at + 16 < cap; i++) at += (size_t)snprintf(s + at, cap - at, "%s>", names[i < top ? stack[i] : cur]);
    if (!top) snprintf(s, cap, "%s", names[cur]);
}
/* called with mu held, BEFORE the event is applied */
static void event(const char *what) {
    uint64_t now, peak;
    fp(&now, &peak);
    if (peak > seen_peak) {
        seen_peak = peak;
        memset(snap_res, 0, sizeof snap_res); memset(snap_live, 0, sizeof snap_live); memset(snap_cnt, 0, sizeof snap_cnt);
        snap_small = 0;
        for (size_t i = 0; i < CAP; i++) if (tab[i].p) {
            if (tab[i].n >= BIG) {
                snap_res[tab[i].site] += (double)resident(tab[i].p, tab[i].n);
                snap_live[tab[i].site] += (double)tab[i].n;
                snap_cnt[tab[i].site]++;
            } else snap_small += (double)tab[i].n;
        }
        snap_fp = (double)now; snap_peak = (double)peak; snap_rss = rss();
        stackstr(snap_stack, sizeof snap_stack);
        snprintf(snap_what, sizeof snap_what, "%s", what);
    }
    if (trace < 0) { const char *t = getenv("LEDGER_TRACE"); trace = t && *t == '1'; }
    if (trace && what[0] == '+') {
        char s[256];
        stackstr(s, sizeof s);
        double res = 0;
        for (size_t i = 0; i < CAP; i++) if (tab[i].p && tab[i].n >= BIG) res += (double)resident(tab[i].p, tab[i].n);
        malloc_statistics_t ms;
        malloc_zone_statistics(NULL, &ms);
        fprintf(stderr, "LTRACE %s fp %.1f peak %.1f live_resident %.1f zone_in_use %.1f zone_allocated %.1f stages %s\n",
                what, now / 1048576.0, peak / 1048576.0, res / 1048576.0, ms.size_in_use / 1048576.0,
                ms.size_allocated / 1048576.0, s);
    }
}
static void atrace(const char *op, size_t n, const char *file, int line) {
    if (trace != 1 || n < (1u << 20)) return;
    uint64_t now, peak;
    fp(&now, &peak);
    const char *b = strrchr(file, '/');
    fprintf(stderr, "LALLOC %s %.2f MiB at %s:%d fp %.1f\n", op, n / 1048576.0, b ? b + 1 : file, line, now / 1048576.0);
}
void *ledger_malloc(size_t n, const char *file, int line) {
    pthread_mutex_lock(&mu);
    if (n >= BIG) event("malloc");
    atrace("malloc", n, file, line);
    void *p = (malloc)(n);
    put(p, n, site(file, line));
    pthread_mutex_unlock(&mu);
    return p;
}
void *ledger_calloc(size_t k, size_t n, const char *file, int line) {
    pthread_mutex_lock(&mu);
    if (k * n >= BIG) event("calloc");
    atrace("calloc", k * n, file, line);
    void *p = (calloc)(k, n);
    put(p, k * n, site(file, line));
    pthread_mutex_unlock(&mu);
    return p;
}
void *ledger_realloc(void *p, size_t n, const char *file, int line) {
    pthread_mutex_lock(&mu);
    event("realloc");
    del(p);
    void *q = (realloc)(p, n);
    if (q) put(q, n, site(file, line));
    pthread_mutex_unlock(&mu);
    return q;
}
void ledger_free(void *p, const char *file, int line) {
    (void)file; (void)line;
    if (!p) return;
    pthread_mutex_lock(&mu);
    size_t i = h(p);
    while (tab[i].p && tab[i].p != p) i = (i + 1) & (CAP - 1);
    if (tab[i].p && tab[i].n >= BIG) event("free");
    if (tab[i].p) atrace("free", tab[i].n, sfile[tab[i].site], sline[tab[i].site]);
    del(p);
    (free)(p);
    pthread_mutex_unlock(&mu);
}
void ledger_stage(int stage, int in) {
    pthread_mutex_lock(&mu);
    char w[32];
    snprintf(w, sizeof w, "%c%s", in ? '+' : '-', names[in ? stage : cur]);
    event(w);
    if (in) { if (top < 32) stack[top++] = cur; cur = stage; }
    else cur = top ? stack[--top] : PS_SHELL;
    pthread_mutex_unlock(&mu);
}
__attribute__((destructor)) static void ledger_end(void) {
    pthread_mutex_lock(&mu);
    event("exit");
    const double M = 1048576.0;
    double tracked = snap_small;
    fprintf(stderr, "LEDGER peak_fp %.2f maxrss %.2f fp_at_snapshot %.2f at %s stages %s\n", snap_peak / M,
            snap_rss / M, snap_fp / M, snap_what, snap_stack);
    for (int s = 0; s < nsites; s++) if (snap_cnt[s]) {
        fprintf(stderr, "LEDGER site %s:%d resident %.2f live %.2f count %d\n", sfile[s], sline[s], snap_res[s] / M,
                snap_live[s] / M, snap_cnt[s]);
        tracked += snap_res[s];
    }
    fprintf(stderr, "LEDGER small %.2f\nLEDGER other %.2f\n", snap_small / M, (snap_fp - tracked) / M);
    pthread_mutex_unlock(&mu);
}
/* CLAUDE 2026-12-24 (lane M1): mmap and munmap, recorded like malloc and free */
void *ledger_mmap(void *a, size_t n, int prot, int flags, int fd, off_t off, const char *file, int line) {
    pthread_mutex_lock(&mu);
    if (n >= BIG) event("mmap");
    atrace("mmap", n, file, line);
    void *p = (mmap)(a, n, prot, flags, fd, off);
    if (p != MAP_FAILED) put(p, n, site(file, line));
    pthread_mutex_unlock(&mu);
    return p;
}
int ledger_munmap(void *p, size_t n, const char *file, int line) {
    pthread_mutex_lock(&mu);
    size_t i = h(p);
    while (tab[i].p && tab[i].p != p) i = (i + 1) & (CAP - 1);
    if (tab[i].p && tab[i].n >= BIG) event("munmap");
    if (tab[i].p) atrace("munmap", tab[i].n, file, line);
    del(p);
    int rc = (munmap)(p, n);
    pthread_mutex_unlock(&mu);
    return rc;
}
