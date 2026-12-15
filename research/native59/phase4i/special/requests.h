/* SPDX-License-Identifier: Apache-2.0
 * Request counts only in the speculative analysis, including any rebuild
 * it invokes. Reallocation counts the full request, not an increment. */
typedef struct {
    uint64_t active, fail_first, calls, bytes, largest, refused;
} request_log;
extern _Thread_local request_log speculative;

#ifdef COUNT_REQUESTS
_Thread_local request_log speculative;

static int refused(size_t n) {
    if (!speculative.active) return 0;
    speculative.calls++;
    speculative.bytes += n;
    if (n > speculative.largest) speculative.largest = n;
    if (!speculative.fail_first || speculative.calls != 1) return 0;
    speculative.refused++;
    return 1;
}

static void *tracked_malloc(size_t n) {
    return refused(n) ? NULL : malloc(n);
}
static void *tracked_calloc(size_t n, size_t size) {
    return refused(n * size) ? NULL : calloc(n, size);
}
static void *tracked_realloc(void *p, size_t n) {
    return refused(n) ? NULL : realloc(p, n);
}
#define malloc tracked_malloc
#define calloc tracked_calloc
#define realloc tracked_realloc
#endif
