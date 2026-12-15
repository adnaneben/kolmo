/* SPDX-License-Identifier: Apache-2.0
 * Phase 4H private B prototype. Inputs disjoint, sizes trusted capacities.
 * Encoded bytes need an outer integrity check and exact raw length.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t Byte;
typedef uint32_t Word;
enum {
    MAX_RAW = 128u << 20, BLOCK = 4u << 20, STEP = 1u << 18,
    SAMPLES = BLOCK/STEP, SPAN = 4096
};
#include "order.h"
#include "runs.h"

size_t h4b_enc(const unsigned char *in, size_t n, unsigned char *dst, size_t cap) {
    if (!in || !dst || n < 13 || n > MAX_RAW || cap < 12) return 0;
    size_t m = n < BLOCK ? n : BLOCK;
    Word *work = malloc(3*(m+1)*sizeof *work);
    Model *model = malloc(sizeof *model);
    Byte *tmp = malloc(3+n+(n+BLOCK-1)/BLOCK+3*SAMPLES);
    size_t ans = 0;
    if (!work || !model || !tmp) goto done;
    memcpy(tmp,"HB1",3);
    size_t size = 3;
    for (size_t p = 0; p < n; p += BLOCK) {
        unsigned b = n-p > BLOCK ? BLOCK : (unsigned)(n-p);
        Word samples[SAMPLES];
        unsigned k = 1+(b-1)/STEP;
        Byte *last = (Byte *)work, *aux = (Byte *)(work+m+1);
        /* k-th compact byte overwrites only an already consumed order word. */
        column(in+p,b,work,last,samples,STEP);
        size_t z = pack(last,b,tmp+size+1+3*k,aux,model);
        if (z && z+3*k < b) {
            tmp[size++] = 1;
            for (unsigned j = 0; j < k; ++j) {
                Word v = samples[j];
                for (unsigned i = 0; i < 3; ++i) tmp[size++] = (Byte)(v >> (8*i));
            }
            size += z;
        } else {
            tmp[size++] = 0;
            memcpy(tmp+size,in+p,b);
            size += b;
        }
    }
    if (size < n && size <= cap) {
        memcpy(dst,tmp,size);
        ans = size;
    }
done:
    free(work);
    free(model);
    free(tmp);
    return ans;
}

int h4b_dec(const unsigned char *src, size_t z, unsigned char *out, size_t n) {
    if (!src || !out || z < 12 || z >= n || n > MAX_RAW || memcmp(src,"HB1",3)) return 1;
    size_t m = n < BLOCK ? n : BLOCK;
    Word *work = malloc((m+1)*sizeof *work);
    Model *model = malloc(sizeof *model);
    Byte *tmp = malloc(n);
    int bad = 1;
    if (!work || !model || !tmp) goto done;
    size_t at = 3;
    for (size_t p = 0; p < n; p += BLOCK) {
        unsigned b = n-p > BLOCK ? BLOCK : (unsigned)(n-p);
        if (at == z) goto done;
        unsigned mode = src[at++];
        if (!mode) {
            if (z-at < b) goto done;
            memcpy(tmp+p,src+at,b);
            at += b;
        } else {
            Word samples[SAMPLES];
            unsigned k = 1+(b-1)/STEP;
            if (mode != 1 || z-at < 3*k) goto done;
            for (unsigned j = 0; j < k; ++j) {
                samples[j] = src[at] + ((Word)src[at+1]<<8) + ((Word)src[at+2]<<16);
                at += 3;
            }
            size_t used = unpack(tmp+p,b,src+at,z-at,model);
            if (!used || used+3*k >= b || !recover(tmp+p,b,work,samples,STEP)) goto done;
            at += used;
        }
    }
    if (at == z) {
        memcpy(out,tmp,n);
        bad = 0;
    }
done:
    free(work);
    free(model);
    free(tmp);
    return bad;
}
