/* SPDX-License-Identifier: Apache-2.0
 * Compile-time hooks for the private frame and parallel helpers only. */
#ifndef G4_HOOK_H
#define G4_HOOK_H
#include <pthread.h>
#include <stdlib.h>
void *tracked_malloc(size_t);
void *tracked_calloc(size_t, size_t);
void tracked_free(void *);
int tracked_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
#ifdef G4_TRACE
#define malloc tracked_malloc
#define calloc tracked_calloc
#define free tracked_free
#define pthread_create tracked_create
#endif
#endif
