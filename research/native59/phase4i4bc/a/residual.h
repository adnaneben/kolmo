/* SPDX-License-Identifier: Apache-2.0
 * Residual leaf study for generated op-6 graphs. Caller owns disjoint
 * buffers. No registry entry. State is zeroed once per leaf.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>

typedef struct {
    uint16_t count[65][256][2];
    uint8_t value[32768], confidence[32768];
} ar_model;
_Static_assert(sizeof(ar_model) == 132096, "fixed image workspace");

static unsigned ar_class(unsigned v) {
    return (v != 0) + (v > 4) + (v > 15);
}
static int ar_signed(unsigned v) {
    return (v & 1) ? -(int)(v / 2) - 1 : (int)(v / 2);
}
static uint8_t ar_wrap(int v) {
    unsigned u = (uint8_t)v;
    return (uint8_t)(u < 128 ? 2*u : 2*(255-u)+1);
}
static void ar_observe(uint16_t pair[2], unsigned bit) {
    ++pair[bit];
    if (pair[0] + pair[1] >= 4096) {
        pair[0] = (pair[0]+1) / 2;
        pair[1] = (pair[1]+1) / 2;
    }
}

/* In read mode dst is the reconstructed zigzag plane. In write mode
 * history and symbols come from src. Return complete byte count, 0 on
 * refusal or malformed termination. Reads require the exact interval code.
 */
static size_t ar_body(int read_mode, int mode, const uint8_t *src, uint8_t *dst,
                      size_t capacity, size_t m, size_t stride, unsigned channels) {
    if ((mode != 1 && mode != 2) || !src || !dst || capacity < 4 ||
        (channels != 1 && channels != 3) || stride < channels ||
        stride > 8192 || stride % channels || m > (1u<<20) ||
        m < 4*stride || m % stride) return 0;
    ar_model *model = calloc(1,sizeof *model);
    if (!model) return 0;
    const uint8_t *past = read_mode ? dst : src;
    size_t pos = 0;
    uint32_t lo = 0, hi = UINT32_MAX, code = 0;
    if (read_mode)
        for (unsigned j=0; j<4; ++j) code = (code<<8) | src[pos++];
    for (size_t i=0, x=0; i<m; ++i, x=(x+1==stride ? 0 : x+1)) {
        unsigned ch = (unsigned)(x % channels);
        unsigned l = x >= channels ? past[i-channels] : 0;
        unsigned u = i >= stride ? past[i-stride] : 0;
        unsigned a = x >= channels && i >= stride ? past[i-stride-channels] : 0;
        unsigned prev = ch ? past[i-1] : 0;
        unsigned state, sym=0, key=0, pred=0;
        if (mode == 1) {
            state = 4*ar_class(l)+ar_class(u)+16*(ch + (ch==2 && prev>4));
            if (!read_mode) sym = ar_wrap(ar_signed(src[i])-ar_signed(prev));
        } else {
            /* One last successor per equivalence class. Collisions only
             * affect price. Both peers update the same slot in raster order. */
            uint32_t h = l + 257u*u + 65791u*a + 16777619u*prev + 1237u*ch;
            h ^= h>>13; h *= UINT32_C(0x85ebca6b); h ^= h>>16;
            key = h & 32767;
            unsigned age = model->confidence[key];
            pred = age ? model->value[key] : 0;
            state = 16*(age>3 ? 3 : age) + 4*ar_class(l | u) + ar_class(pred);
            if (!read_mode) sym = src[i]^pred;
        }
        unsigned node=1;
        for (unsigned j=0; j<8; ++j) {
            uint16_t *all = model->count[64][node], *near = model->count[state][node];
            unsigned g=all[0]+all[1]+2, f=near[0]+near[1];
            unsigned prior = 16;
            uint64_t top = (uint64_t)near[0]*g + prior*(all[0]+1);
            uint64_t span = (uint64_t)hi-lo+1;
            uint64_t k = span*top/((f+prior)*g);
            if (!k) k=1;
            if (k>=span) k=span-1;
            uint32_t cut = lo+(uint32_t)k;
            unsigned bit = read_mode ? code>=cut : ((sym>>(7-j))&1);
            if (bit) lo=cut; else hi=cut-1;
            ar_observe(near,bit);
            ar_observe(all,bit);
            node=2*node+bit;
            while ((lo>>24)==(hi>>24)) {
                if (pos>=capacity) goto fail;
                if (read_mode) code=(code<<8)|src[pos++];
                else dst[pos++]=(uint8_t)(lo>>24);
                lo <<= 8; hi=(hi<<8)|255;
            }
        }
        if (read_mode) {
            sym=node-256;
            dst[i]=mode==1 ? ar_wrap(ar_signed(sym)+ar_signed(prev)) : (uint8_t)(sym^pred);
        }
        if (mode==2) {
            unsigned age=model->confidence[key];
            model->confidence[key]=past[i]==model->value[key] && age<3 ? (uint8_t)(age+1) :
                                  past[i]==model->value[key] ? 3 : 1;
            model->value[key]=past[i];
        }
    }
    if (read_mode) {
        if (pos!=capacity || code!=lo) goto fail;
    } else {
        if (capacity-pos<4) goto fail;
        for (unsigned j=0; j<4; ++j) dst[pos++]=(uint8_t)(lo>>(24-8*j));
    }
    free(model);
    return pos;
fail:
    free(model);
    return 0;
}
