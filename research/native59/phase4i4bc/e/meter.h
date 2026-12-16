// SPDX-License-Identifier: Apache-2.0
#include <stdlib.h>
void *e_alloc(size_t n, size_t width, int zero, const char *site);
void e_drop(void *p);
void e_choice(void);
#define malloc(n) e_alloc((n),1,0,__func__)
#define calloc(n,w) e_alloc((n),(w),1,__func__)
#define free(p) e_drop((p))
#define realloc(p,n) (abort(),(void*)0)
