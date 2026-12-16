/* SPDX-License-Identifier: Apache-2.0
 * DRI1 is a private byte string, never a graph entry. One grayscale residual plane.
 * Caller owns disjoint buffers. On failure no output length is committed.
 */
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

enum { H = 17, MAX_N = 1 << 20 };
typedef struct { uint16_t v[2]; } pair;
typedef struct { pair table[65][256]; } workspace;

static uint32_t crc(const uint8_t *p, size_t n) {
    uint32_t c = UINT32_MAX;
    while (n--) {
        c ^= *p++;
        for (unsigned j = 0; j < 8; ++j) c = (c >> 1) ^ ((0u-(c&1)) & 0xedb88320u);
    }
    return ~c;
}
static void save(uint8_t *p, uint32_t v) {
    for (unsigned j = 0; j < 4; ++j) p[j] = (uint8_t)(v >> (8*j));
}
static uint32_t load(const uint8_t *p) {
    uint32_t x = 0;
    for (unsigned j = 0; j < 4; ++j) x |= (uint32_t)p[j] << (8*j);
    return x;
}
static void observe(pair *s, unsigned b) {
    ++s->v[b];
    if (s->v[0]+s->v[1]>=4096) {
        s->v[0]=(s->v[0]+1)/2;
        s->v[1]=(s->v[1]+1)/2;
    }
}
static unsigned clip(uint8_t x) { return x < 7 ? x : 7; }
static int legal(size_t n, unsigned w) {
    return n <= MAX_N && w >= 2 && w <= 8192 && n >= 4*w && n%w == 0;
}
/* mode = 1 decode, 0 encode. Either fills residuals or fills compressed bytes. */
static size_t code(int mode, uint8_t *x, size_t n, unsigned w,
                   uint8_t *p, size_t cap, workspace *s) {
    uint32_t lo = 0, hi = UINT32_MAX, val = 0;
    size_t k = 0;
    if (!s || cap < 4) return 0;
    memset(s,0,sizeof *s);
    if (mode) while (k < 4) val = (val << 8) | p[k++];
    for (size_t i = 0; i < n; ++i) {
        unsigned left = i%w ? clip(x[i-1]) : 0;
        unsigned up = i>=w ? clip(x[i-w]) : 0;
        unsigned base = left*8+up, prefix = 1;
        for (unsigned j = 8; j; --j) {
            pair *g = &s->table[64][prefix], *a = &s->table[base][prefix];
            unsigned sum = g->v[0]+g->v[1]+2;
            unsigned zero = a->v[0]*sum + 8*(g->v[0]+1);
            unsigned all = (a->v[0]+a->v[1]+8)*sum;
            uint64_t span = (uint64_t)hi-lo+1;
            uint64_t step = span*zero/all;
            if (!step) step=1;
            if (step >= span) step=span-1;
            uint32_t cut = lo+(uint32_t)step;
            unsigned bit = mode ? val>=cut : (x[i]>>(j-1))&1;
            if (bit) lo=cut; else hi=cut-1;
            observe(a,bit);
            observe(g,bit);
            prefix=prefix*2+bit;
            while ((lo^hi)<(1u<<24)) {
                if (k >= cap) return 0;
                if (mode) val=(val<<8)|p[k++];
                else p[k++]=(uint8_t)(lo>>24);
                lo<<=8;
                hi=(hi<<8)|255;
            }
        }
        if (mode) x[i]=(uint8_t)(prefix-256);
    }
    if (mode) return k == cap && val == lo ? k : 0;
    if (cap-k<4) return 0;
    for (int j=3;j>=0;--j) p[k++]=(uint8_t)(lo>>(8*j));
    return k;
}
static size_t write_dri(uint8_t *x, size_t n, unsigned w, uint8_t *p, size_t cap, workspace *s) {
    if (!s || !legal(n,w) || cap<=H) return 0;
    size_t z=code(0,x,n,w,p+H,cap-H<n ? cap-H : n,s);
    int raw=!z || z>=n;
    if (raw) {
        if (cap-H<n) return 0;
        memcpy(p+H,x,n);
        z=n;
    }
    memcpy(p,"DRI1",4);
    save(p+4,(uint32_t)n);
    save(p+8,w);
    save(p+12,crc(x,n));
    p[16]=(uint8_t)!raw;
    return H+z;
}
static size_t read_dri(uint8_t *p, size_t z, uint8_t *x, size_t cap, unsigned w, workspace *s) {
    if (!s || z<=H || memcmp(p,"DRI1",4) || load(p+8)!=w || p[16]>1) return 0;
    size_t n=load(p+4);
    if (n>cap || !legal(n,w)) return 0;
    if (p[16]) {
        if (z-H>=n || !code(1,x,n,w,p+H,z-H,s)) return 0;
    } else {
        if (z-H!=n) return 0;
        memcpy(x,p+H,n);
    }
    return crc(x,n)==load(p+12) ? n : 0;
}
int main(int argc, char **argv) {
#ifdef __APPLE__
    if (pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0) || qos_class_self()!=QOS_CLASS_BACKGROUND) return 9;
#endif
    if (argc!=3) return 2;
    unsigned w=(unsigned)strtoul(argv[1],NULL,10);
    size_t n=strtoul(argv[2],NULL,10);
    if (!legal(n,w)) return 3;
    uint8_t *a=malloc(n), *b=malloc(n), *out=malloc(n+H+1), *tmp=malloc(n+H);
    workspace *s=malloc(sizeof *s);
    if (!a||!b||!out||!tmp||!s) return 4;
    if (fread(a,1,n,stdin)!=n || fgetc(stdin)!=EOF) return 5;
    size_t z=write_dri(a,n,w,out,n+H,s);
    if (!z || write_dri(a,n,w,tmp,z,s)!=z || memcmp(out,tmp,z) ||
        write_dri(a,n,w,tmp,z-1,s) || write_dri(a,n,w,tmp,z,NULL)) return 6;
    if (read_dri(out,z,b,n-1,w,s) || read_dri(out,z+1,b,n,w,s) ||
        read_dri(out,z-1,b,n,w,s) || read_dri(out,z,b,n,w,NULL) ||
        read_dri(out,z,b,n,w+1,s)) return 7;
    out[13]^=1;
    if (read_dri(out,z,b,n,w,s)) return 8;
    out[13]^=1;
    if (read_dri(out,z,b,n,w,s)!=n || memcmp(a,b,n)) return 10;
    if (fwrite(out,1,z,stdout)!=z || fflush(stdout)) return 11;
    free(s); free(tmp); free(out); free(b); free(a);
    return 0;
}
