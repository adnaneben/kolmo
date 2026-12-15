/* SPDX-License-Identifier: Apache-2.0 */
#include <stdlib.h>
void *f_request(size_t, size_t, int, const char *);
void f_release(void *);
#define malloc(n) f_request(1, (n), 0, __func__)
#define calloc(k,n) f_request((k), (n), 1, __func__)
#define free(p) f_release(p)
#define realloc(p,n) (abort(), (void *)0)
