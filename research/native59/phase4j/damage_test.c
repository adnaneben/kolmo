/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code (lane C). Damaged P4J1 frames of real files must be refused, and
 * refusing them must not crash or touch memory the decoder does not own. Meant to be built with
 * -fsanitize=address,undefined (build.sh target `damage`).
 *
 *   damage_test [-n FLIPS] FILE...
 * For each file: pack it with policy B4_P4J (one thread), check that it decodes, then decode
 *  - FLIPS frames with one bit flipped (seeded): half of them inside the header and the entry table, where every
 *    field is validated before use, the other half anywhere (payloads: caught by the run decoder, the chain-end
 *    rows of the inverse or the CRC);
 *  - FLIPS frames with one byte replaced by a random value;
 *  - FLIPS truncated frames (random lengths 0..z-1, plus every length 0..min(z,96) and z-1);
 * each from an exact-size copy, at 1 to 4 threads in turn. Every one must be refused (b4_unpack != 0).
 * Prints one line per file; exit status 1 on the first damaged frame that is accepted. */
#include "frame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t state=UINT64_C(0xC0C0C0C020261217);
static uint64_t rnd(void) { /* splitmix64 */
    uint64_t z=(state+=UINT64_C(0x9E3779B97F4A7C15));
    z=(z^(z>>30))*UINT64_C(0xBF58476D1CE4E5B9);
    z=(z^(z>>27))*UINT64_C(0x94D049BB133111EB);
    return z^(z>>31);
}
static void *xmalloc(size_t n) {
    void *p=malloc(n?n:1);
    if(!p) { fprintf(stderr,"out of memory\n"); exit(2); }
    return p;
}
static unsigned long tried;
static void refuse(const uint8_t *g,size_t len,uint8_t *back,size_t n,const char *what,size_t at,const char *path) {
    uint8_t *h=xmalloc(len); /* exact size, so that the sanitizer sees any read past the frame */
    memcpy(h,g,len);
    if(!b4_unpack(h,len,back,n,1+(int)(tried%4))) {
        fprintf(stderr,"ACCEPTED: %s at %zu, %s\n",what,at,path);
        exit(1);
    }
    tried++;
    free(h);
}
int main(int argc,char **argv) {
    int a=1;
    unsigned flips=200;
    if(a+1<argc && !strcmp(argv[a],"-n")) { flips=(unsigned)strtoul(argv[a+1],NULL,10); a+=2; }
    for(;a<argc;a++) {
        FILE *f=fopen(argv[a],"rb");
        if(!f) { perror(argv[a]); return 2; }
        fseek(f,0,SEEK_END);
        size_t n=(size_t)ftell(f);
        fseek(f,0,SEEK_SET);
        uint8_t *x=xmalloc(n);
        if(fread(x,1,n,f)!=n) { perror(argv[a]); return 2; }
        fclose(f);
        size_t cap=b4_bound(n);
        uint8_t *fr=xmalloc(cap),*back=xmalloc(n),*g=xmalloc(cap);
        size_t z=b4_pack(x,n,fr,cap,B4_P4J,1);
        if(!z || b4_unpack(fr,z,back,n,1) || memcmp(back,x,n)) { fprintf(stderr,"round trip failed: %s\n",argv[a]); return 1; }
        /* header and entries: walk the table as FORMAT.md lays it out */
        uint32_t block=fr[8]|(uint32_t)fr[9]<<8|(uint32_t)fr[10]<<16|(uint32_t)fr[11]<<24;
        unsigned count=block?(unsigned)((n+block-1)/block):0;
        size_t table=16;
        for(unsigned i=0;i<count;i++) table+=8+4*(size_t)fr[table+6];
        unsigned long before=tried;
        for(unsigned k=0;k<flips;k++) {
            size_t at=k&1?(size_t)(rnd()%table):(size_t)(rnd()%z);
            memcpy(g,fr,z);
            g[at]^=(uint8_t)(1u<<(rnd()%8));
            refuse(g,z,back,n,"bit flip",at,argv[a]);
            memcpy(g,fr,z);
            uint8_t v=(uint8_t)(1+rnd()%255);
            at=(size_t)(rnd()%z);
            g[at]^=v;
            refuse(g,z,back,n,"byte change",at,argv[a]);
            size_t len=(size_t)(rnd()%z);
            refuse(fr,len,back,n,"cut",len,argv[a]);
        }
        for(size_t len=0;len<=96 && len<z;len++) refuse(fr,len,back,n,"cut",len,argv[a]);
        refuse(fr,z-1,back,n,"cut",z-1,argv[a]);
        printf("damage_test: %s n=%zu z=%zu blocks=%u table=%zu bytes: %lu damaged frames refused\n",
               argv[a],n,z,count,table,tried-before);
        free(x); free(fr); free(back); free(g);
    }
    return 0;
}
