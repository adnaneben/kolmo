/* SPDX-License-Identifier: Apache-2.0
 * Encoder-only M4 ablation for filter 4. Reuse one table and one
 * destination. Both matchers initialise their own table on entry. */
#include "../copies.h"
#include "../../../phase3/filters.h"
#if defined(P4_RETRY_SCREEN)
#include <stdio.h>
#endif

size_t p4_retry_copies(const uint8_t *x,size_t n,uint8_t *res,void *table)
{
    size_t sparse=p4_copies(x,n,res,table);
    int retry=!sparse || sparse>7*n/8;
    size_t result=retry?p3_copies(x,n,res,table):sparse;
#if defined(P4_RETRY_SCREEN)
    fprintf(stderr,"%zu %d %zu\n",sparse,retry,result);
#endif
    return result;
}
