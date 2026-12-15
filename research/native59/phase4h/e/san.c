/* Standalone ASan / UBSan test, fault injection and atomic-output checks. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static int ticket;
static void *trial_malloc(size_t n) { return --ticket==0?NULL:malloc(n); }
static void *trial_calloc(size_t n, size_t s) { return --ticket==0?NULL:calloc(n,s); }
#define malloc trial_malloc
#define calloc trial_calloc
#include "e.c"

static void unchanged(byte *out, size_t n) {
    for (size_t i=0; i<n; i++) assert(out[i]==77);
}

static u32 state=0xe40a;
static u32 number(void) {
    state=state*1664525u+1013904223u;
    return state;
}

int main(void) {
    const u32 cases[]={0,1,18,19,20,21,22,23,24,25,31,32,48,49,63,64,65,127,
        128,129,255,256,257,4095,4096,4097,65534,65535,65536,65537,65538,
        131071,131072,131073,262145};
    u32 success=0, declined=0, rejected=0, valid=0, cuts=0;
    for (u32 t=0;t<sizeof cases/sizeof *cases;t++) {
        u32 n=cases[t], cap=2*n+4096;
        byte *p=malloc(n+1), *q=malloc(cap), *dst=malloc(n+1), *alt=malloc(cap);
        for (u32 i=0;i<n;i++) {
            p[i]=(byte)(t%4==0?number()>>24:t%4==1?0:t%4==2?i%29:number()>>30);
        }
        memset(q,77,cap);
        ticket=0;
        size_t z=h4e_enc(p,n,q,cap);
        if (z) {
            success++;
            assert(z<n);
            memset(alt,77,cap);
            for (ticket=1;ticket<=2;) {
                int target=ticket;
                assert(!h4e_enc(p,n,alt,cap));
                unchanged(alt,cap);
                ticket=target+1;
            }
            ticket=0;
            assert(!h4e_enc(p,n,alt,z-1));
            unchanged(alt,cap);
            assert(h4e_enc(p,n,alt,z)==z && !memcmp(q,alt,z));
            unchanged(alt+z,cap-z);
            assert(h4e_enc(p,n,alt,z)==z && !memcmp(q,alt,z));
            memset(dst,77,n+1);
            ticket=1;
            assert(h4e_dec(q,z,dst,n));
            unchanged(dst,n+1);
            ticket=0;
            assert(h4e_dec(q,z,dst,n-1));
            assert(h4e_dec(q,z,dst,n+1));
            assert(h4e_dec(q,z+1,dst,n));
            unchanged(dst,n+1);
            assert(!h4e_dec(q,z,dst,n) && !memcmp(p,dst,n) && dst[n]==77);
            memset(dst,77,n+1);
            for (size_t cut=0;cut<z;cut++) {
                if (z>1024 && cut>9 && cut<z-3) continue;
                assert(h4e_dec(q,cut,dst,n));
                unchanged(dst,n+1);
                cuts++;
            }
            for (size_t i=0;i<(z<128?z*8:64);i++) {
                size_t bit=z<128?i:(number()%(z*8));
                q[bit/8]^=1u<<(bit%8);
                if (h4e_dec(q,z,dst,n)) {
                    rejected++;
                    unchanged(dst,n+1);
                } else {
                    valid++;
                    assert(dst[n]==77);
                    memset(dst,77,n+1);
                }
                q[bit/8]^=1u<<(bit%8);
            }
        } else {
            declined++;
            unchanged(q,cap);
        }
        free(p); free(q); free(dst); free(alt);
    }
    printf("accepted=%u declined=%u rejected_cuts=%u rejected_flips=%u legal_flips=%u\n",
           success,declined,cuts,rejected,valid);
    return 0;
}
