/* Force-include in the selected private codec's translation units only. */
#ifndef F4JP_TRACE_H
#define F4JP_TRACE_H
#include <stdlib.h>
void *f4_malloc(size_t);
void *f4_calloc(size_t, size_t);
void f4_free(void *);
#define malloc f4_malloc
#define calloc f4_calloc
#define free f4_free
/* Additional allocator paths must be explicitly accounted for. */
#define realloc f4_unmodelled_realloc
#define aligned_alloc f4_unmodelled_aligned_alloc
#endif
