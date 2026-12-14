/* SPDX-License-Identifier: Apache-2.0 */
#include "compact.h"
#include "trial.h"
#include <string.h>

/* Invert the stable sort. Row r (one-based) in the first column points
 * to the original position i (zero-based, sentinel omitted) of that
 * occurrence. Starting at primary spells the text in forward order.
 * The sentinel suffix is row zero, reached once after exactly n steps.
 * The column is dead after constructing this inverse permutation. */
int n59_invert(uint8_t *column,size_t n,uint32_t primary,void *work,size_t bytes) {
    if (!n) return primary?-1:0;
    if (!column || !work || n>N59_MAX || bytes<4*n || !primary || primary>n) return -1;
    uint8_t *table=work;
    uint32_t end[256]={0};
    for (size_t i=0;i<n;i++) ++end[column[i]];
    uint32_t sum=0;
    for (unsigned c=0;c<256;c++) {
        unsigned freq=end[c];
        end[c]=sum;
        sum+=freq;
    }
    /* At most 27 bits for i. Above 16 MiB keep the high five symbol
     * bits, then recover the other three by searching the eight ends
     * of the corresponding first-column group. Equal ends are legal. */
    unsigned compact=n>(1u<<24);
#ifdef N59_FORCE_WIDE
    compact=1;
#endif
    for (uint32_t i=0;i<n;i++) {
        unsigned c=column[i];
        uint32_t entry=compact?(i<<5)|(c>>3):(i<<8)|c;
        memcpy(table+4*end[c]++,&entry,4);
    }
    uint32_t row=primary;
    for (size_t i=0;i<n;i++) {
        if (!row) return -1;
        uint32_t entry;
        memcpy(&entry,table+4*(row-1),4);
        unsigned c=entry&255u;
        if (compact) {
            c=(entry&31u)<<3;
            c+=4*(row>end[c+3]);
            c+=2*(row>end[c+1]);
            c+=row>end[c];
        }
        column[i]=(uint8_t)c;
        uint32_t next=entry>>(compact?5:8);
        row=next+(next>=primary);
    }
    return row?-1:0;
}
