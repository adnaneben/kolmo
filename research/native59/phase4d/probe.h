/* SPDX-License-Identifier: Apache-2.0
 * Interpose at compile time only in tested code, including transform,
 * KRANS and parallel objects. Works without GNU linker wrapping. */
#ifndef KOLMO_D4_PROBE_H
#define KOLMO_D4_PROBE_H
#include <stdlib.h>
#include <stdint.h>

typedef struct { size_t peak,calls; } Usage;
void begin_trace(size_t fail_at,int meet);
Usage end_trace(size_t bound);
void *trace_malloc(size_t);
void *trace_calloc(size_t,size_t);
void trace_free(void *);
#ifdef D4_TRACE
#define malloc trace_malloc
#define calloc trace_calloc
#define free trace_free
#endif
#endif
