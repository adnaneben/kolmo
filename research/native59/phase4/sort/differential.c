/* SPDX-License-Identifier: Apache-2.0 */
#include "../../phase3/sort/sort.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int frozen_sampled(const uint8_t *,uint32_t,uint8_t *,uint32_t,uint32_t *,
                   size_t,void *,size_t);
size_t frozen_bytes(uint32_t);

static uint64_t levels, old_resets, new_resets, clear_bytes;
static unsigned checks;
static uint32_t state = 0x2d09ab12;
static uint32_t next(void)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

void p4_sort_audit(uint32_t n, uint32_t m, int reduced, int large)
{
    ++levels;
    if (!reduced) return;
    old_resets += (uint64_t)n * (m ? 10 : 5);
    new_resets += (uint64_t)n * (m > 1 ? 2 : 1) * large;
    clear_bytes += (uint64_t)(4*(n/2)) * (m > 1 ? 2 : 1);
}

static void compare(unsigned family, uint32_t n, int output)
{
    uint32_t step = 1;
    while (n > 256*step) step *= 2;
    if (!output && step < (1u<<24)) step <<= next() % 4;
    unsigned count = (n+step-1)/step;
    uint32_t r[258],s[258];
    size_t bytes = p3_sort_bytes(n);
    assert(bytes == frozen_bytes(n));
    uint8_t *x = malloc(n+1), *a = malloc(n+2), *b = malloc(n+2), *work = malloc(bytes+1);
    assert(x && a && b && work);
    for (uint32_t i=0; i<n; ++i) {
        uint32_t v = next();
        switch (family) {
        case 0: x[i] = (uint8_t)v; break;
        case 1: x[i] = (uint8_t)(v&3); break;
        case 2: x[i] = i%2 ? 0 : (uint8_t)(1+(v&7)); break;
        case 3: x[i] = (uint8_t)((i/53)%16); break;
        case 4: x[i] = (uint8_t)"mississippi"[i%11]; break;
        case 5: x[i] = (uint8_t)(v%16 ? 0 : (v>>8)); break;
        case 6: x[i] = (uint8_t)((i/2)%3 + (i%2 ? 0 : 3)); break;
        case 7: x[i] = (uint8_t)((i+1)%255); break;
        default: x[i] = (uint8_t)(i%2); break;
        }
    }
    memset(r,0x23,sizeof(r));
    memset(s,0x23,sizeof(s));
    a[0]=b[0]=a[n+1]=b[n+1]=work[bytes]=0x5a;
    memset(work,0xa5,bytes);
    assert(!frozen_sampled(x,n,a+1,step,r+1,count,work,bytes));
    assert(work[bytes] == 0x5a);
    memset(work,0x9f,bytes);
    levels=old_resets=new_resets=clear_bytes=0;
    assert(!p3_sort_sampled(x,n,b+1,step,s+1,count,work,bytes));
    assert(!memcmp(a,b,n+2) && !memcmp(r,s,sizeof(r)));
    assert(b[0] == 0x5a && b[n+1] == 0x5a && work[bytes] == 0x5a);
    assert(s[0] == 0x23232323 && s[count+1] == 0x23232323);
    if (output) printf("%u\t%u\t%u\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64
                       "\t%" PRIu64 "\n",family,n,count,levels,old_resets,new_resets,clear_bytes);
    ++checks;
    free(x); free(a); free(b); free(work);
}

int main(void)
{
    puts("family\tn\tsamples\tlevels\tp3_reset_symbols\tp4_reset_symbols\tp4_clear_bytes");
    for (unsigned family=0; family<9; ++family) {
        for (unsigned i=0; i<400; ++i)
            compare(family, i<205 ? i : next()%8193, 0);
        compare(family, 1048577, 1);
    }
    fprintf(stderr,"%u sampled comparisons matched Phase 3\n",checks);
}
