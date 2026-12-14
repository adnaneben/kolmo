/* SPDX-License-Identifier: Apache-2.0
 * In-memory component checks. No container format or routing decision. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ksa/ksa.h"
#include "kbwt/kbwt.h"
#include "krange/krange.h"
#include "klzp/klzp.h"
#include "kqlfc/kqlfc.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s failed\n",__LINE__,#x); exit(1); } } while (0)
enum { LIMIT=262145, CAP=4*LIMIT+1024 };
static uint8_t input[LIMIT], pre[CAP], column[CAP], ranks[2*CAP], packed[8*CAP];
static uint8_t decoded[2*CAP], restored[CAP], plain[LIMIT];
static uint32_t sa[CAP], seed=17;
static uint64_t digest=14695981039346656037ULL;
static void mix(uint32_t v) { digest=(digest^v)*1099511628211ULL; }
static size_t roundtrip(uint32_t n, unsigned mode) {
    size_t m=n, k, z;
    uint32_t primary;
    if (mode&1) CHECK(!klzp_encode(input,n,pre,sizeof pre,&m));
    else memcpy(pre,input,n);
    CHECK(m<=CAP);
    CHECK(!ksa_build(pre,(uint32_t)m,sa));
    CHECK(!kbwt_forward(pre,(uint32_t)m,sa,column,&primary));
    k=m;
    if (mode&2) CHECK(!kqlfc_encode(column,m,ranks,sizeof ranks,&k));
    else memcpy(ranks,column,k);
    CHECK(!krange_encode(ranks,k,packed,sizeof packed,&z));
    mix(primary); mix((uint32_t)m); mix((uint32_t)k); mix((uint32_t)z);
    for (size_t i=0;i<z;i++) mix(packed[i]);
    CHECK(!krange_decode(packed,z,decoded,k));
    CHECK(!memcmp(decoded,ranks,k));
    if (mode&2) CHECK(!kqlfc_decode(decoded,k,column,m));
    else memcpy(column,decoded,m);
    CHECK(!kbwt_inverse(column,(uint32_t)m,primary,restored));
    CHECK(!memcmp(restored,pre,m));
    if (mode&1) CHECK(!klzp_decode(restored,m,plain,n));
    else memcpy(plain,restored,n);
    CHECK(!memcmp(input,plain,n));
    return z;
}
int main(void) {
    const uint32_t sizes[]={0,1,2,3,4,7,15,16,31,63,128,255,256,257,1023,4096,65535,65536,65537,LIMIT};
    unsigned runs=0;
    for (unsigned kind=0;kind<6;kind++) {
        size_t totals[4]={0};
        for (uint32_t i=0;i<LIMIT;i++) {
            seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
            const uint8_t choices[]={0,255,(uint8_t)i,(uint8_t)(seed&3),(uint8_t)seed,(uint8_t)("the rain in Spain\n"[i%18])};
            input[i]=choices[kind];
        }
        for (size_t i=0;i<sizeof sizes/sizeof *sizes;i++)
            for (unsigned mode=0;mode<4;mode++) { totals[mode]+=roundtrip(sizes[i],mode); runs++; }
        printf("family %u payload bytes: %zu %zu %zu %zu\n",kind,totals[0],totals[1],totals[2],totals[3]);
    }
    printf("%u exact pipelines, fingerprint %016llx\n",runs,(unsigned long long)digest);
}
