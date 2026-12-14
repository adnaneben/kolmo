/* SPDX-License-Identifier: Apache-2.0
 * Direct KSA on two concatenated copies, research-only kbz2 integration.
 * The lexicographic order of the suffixes starting in copy 1 is the
 * rotation order. Equal rotations sort by decreasing start offset. */
#include "ksa/ksa.h"
typedef struct {
    void *block;
    size_t capacity;
} bz_sortws;

static void sortws_free(bz_sortws *s) {
    free(s->block);
    *s=(bz_sortws){0};
}

static int32_t bz_sort(bz_sortws *s,const uint8_t *b,int32_t n,int32_t *ptr) {
    if (n<1 || n>900000) return -2;
    if (n==1) { ptr[0]=0; return 0; }
    uint32_t len=2u*(uint32_t)n;
    size_t workspace=ksa_induced_bytes(len);
    if (workspace==SIZE_MAX || workspace>SIZE_MAX-5u*len) return -2;
    size_t required=5u*len+workspace;
    if (required>s->capacity) {
        sortws_free(s);
        s->block=malloc(required);
        if (!s->block) return -2;
        s->capacity=required;
    }
    /* len is even. A four-byte offset per suffix preserves 8-alignment. */
    uint32_t *sa=s->block;
    uint8_t *scratch=(uint8_t *)(sa+len),*data=scratch+workspace;
    memcpy(data,b,(size_t)n);
    memcpy(data+n,b,(size_t)n);
    if (ksa_induced(data,len,sa,scratch,workspace)) return -2;
    int32_t k=0,origin=-2;
    for (uint32_t j=0;j<len;j++) {
        if (sa[j]>=(uint32_t)n) continue;
        if (!sa[j]) origin=k;
        ptr[k++]=(int32_t)sa[j];
    }
    return origin;
}
