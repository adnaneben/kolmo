/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (R5-verify-review): new file, test only. Lane U's claim (frame.h, frame.c j_decode_bound()):
 * b4_decode_heap() also bounds b4_unpack_ex() WITH a release, at every thread count, multi-block frames included.
 * build.sh heap checks b4_unpack() only (heap_check.c through frame_test.c, trial_heap.c two_blocks). Here the
 * codec's own heap is counted by heap_check.c's allocator (included below, so frame.c, sort.c, inverse.c and pjm.c
 * allocate through it); the frame copy that the release frees is taken from the system allocator, so that freeing it
 * does not lower the count (the bound excludes src and out, as before). For each input, policy 7-12 (frame coded at
 * one thread) and decoder thread count 1-4: peak <= b4_decode_heap(), release called exactly once, output exact, and
 * b4_unpack_ex() with budget = bound - 1 refused without calling the release.
 *   exheap [big]     big: also a 48 MiB word text (lite: two blocks since lane T) and a 70 MiB one (two blocks for
 *                    every policy), normal scale only
 * CLAUDE 2026-12-24 (lane RF): copied unchanged (apart from this note) from claude/p4j-r5-review ca4d5159,
 * verify-r5-review/exheap.c (R5-verify-review finding 3: the release path's heap bound had no permanent test). build.sh
 * heap now builds and runs it: `exheap big` at normal scale and `exheap` at test scale (multi-block frames). The
 * 48 MiB word text has no long repeats, so lite's split guard (frame.c j_enc_split(), lane RF) still cuts it in two
 * and the two-block release path stays covered. */
#include <stdlib.h>
static void *sys_malloc(size_t n) { return malloc(n); }
static void sys_free(void *p) { free(p); }
#include "heap_check.c"
#include <stdio.h>
static uint64_t st;
static uint64_t rnd(void) { /* splitmix64 */
    uint64_t z=(st+=UINT64_C(0x9E3779B97F4A7C15));
    z=(z^(z>>30))*UINT64_C(0xBF58476D1CE4E5B9);
    z=(z^(z>>27))*UINT64_C(0x94D049BB133111EB);
    return z^(z>>31);
}
static const char *words[]={"the ","of ","and ","a ","to ","in ","is ","you ","that ","it ","he ","was ","for ","on ",
    "are ","as ","with ","his ","they ","I ","at ","be ","this ","have ","from ","or ","one ","had ","by ","word ",
    "but ","not "};
static int released;
static void rel(void *ctx) { uint8_t **p=ctx; sys_free(*p); *p=NULL; released++; }
static int bad;
static unsigned long checks;
static void one(const char *name,const uint8_t *x,size_t n) {
    size_t cap=b4_bound(n);
    uint8_t *f=sys_malloc(cap),*back=sys_malloc(n?n:1);
    for(int policy=B4_P4J;policy<=B4_PJM_AUTO;policy++) {
        size_t z=b4_pack(x,n,f,cap,policy,1);
        if(!z) { printf("FAIL pack %s %d\n",name,policy); bad=1; continue; }
        for(int t=1;t<=4;t++) {
            size_t bound=b4_decode_heap(f,z,n,t);
            uint8_t *h=sys_malloc(z); memcpy(h,f,z); memset(back,0,n?n:1); released=0;
            begin_probe();
            int rc=b4_unpack_ex(h,z,back,n,t,SIZE_MAX,rel,&h);
            size_t used=atomic_load(&peak)-initial;
            int ok=!rc && live==initial && used<=bound && released==1 && !h && !memcmp(back,x,n);
            sys_free(h);
            /* one byte less: refused before any work, release not called */
            uint8_t *g=sys_malloc(z); memcpy(g,f,z); released=0;
            if(bound && !b4_unpack_ex(g,z,back,n,t,bound-1,rel,&g)) ok=0;
            if(released || !g) ok=0;
            sys_free(g);
            checks++;
            printf("exheap %s n=%zu policy=%d threads=%d z=%zu peak=%zu bound=%zu slack=%lld %s\n",name,n,policy,t,z,used,
                   bound,(long long)bound-(long long)used,ok?"ok":"FAIL");
            if(!ok) bad=1;
        }
    }
    sys_free(f); sys_free(back);
}
static uint8_t *words_text(size_t n,uint64_t seed) {
    st=seed;
    uint8_t *x=sys_malloc(n);
    for(size_t i=0;i<n;) { const char *s=words[rnd()%32]; for(;*s && i<n;s++) x[i++]=(uint8_t)*s;
        if(!(rnd()&15) && i<n) x[i++]=(uint8_t)(rnd()%10==0?'\n':'0'+rnd()%10); }
    return x;
}
int main(int argc,char **argv) {
    int big=argc>1 && !strcmp(argv[1],"big");
    size_t sizes[]={70000,600000,1200000,2300000};
    for(unsigned s=0;s<sizeof sizes/sizeof *sizes;s++) {
        size_t n=sizes[s];
        uint8_t *x=words_text(n,7+s);
        one("words",x,n);
        /* a repeated unit with sparse edits (COPIED_COLUMN) */
        size_t unit=n/6+1;
        for(size_t i=0;i<unit && i<n;i++) x[i]=(uint8_t)(rnd()%((i/1000)%3==0?256:20));
        for(size_t i=unit;i<n;i++) x[i]=(rnd()%5000==0)?(uint8_t)rnd():x[i-unit];
        one("repeat",x,n);
        /* long runs */
        for(size_t i=0;i<n;) { uint8_t c=(uint8_t)rnd(); size_t L=1+rnd()%((rnd()&7)?8:3000); for(;L-- && i<n;) x[i++]=c; }
        one("runs",x,n);
        /* 32-bit ramp (DIFFERENCE) */
        uint32_t v=0; for(size_t i=0;i+4<=n;i+=4) { v+=1000+(uint32_t)(rnd()%7); memcpy(x+i,&v,4); }
        one("ramp",x,n);
        sys_free(x);
    }
#ifndef P4J_TEST_SCALE
    if(big) {
        size_t bigs[2]={(size_t)48<<20,(size_t)70<<20};
        for(int k=0;k<2;k++) { uint8_t *x=words_text(bigs[k],99+k); one(k?"words70m":"words48m",x,bigs[k]); sys_free(x); }
    }
#else
    (void)big;
#endif
    printf("exheap: %lu checks, %s\n",checks,bad?"FAIL":"every b4_unpack_ex() with a release within b4_decode_heap()");
    return bad;
}
