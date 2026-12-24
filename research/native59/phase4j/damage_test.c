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
 * Prints one line per file; exit status 1 on the first damaged frame that is accepted.
 * CLAUDE 2026-12-17 (lane E): -p POLICY packs with that policy (default B4_P4J = 7; 8-12 write P4J2 frames, the
 * column coded by PJM) and, for P4J2, also decodes every column block's frame with each of the 255 other values of
 * its coder byte (entry byte 7), the CRC recomputed so that only the frame's own checks can refuse it. */
#include "frame.h"
#include <stdio.h>
uint32_t kolmo_crc32c(uint32_t crc,const void *buf,size_t len); /* CLAUDE 2026-12-17 (lane E): frame.c */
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
/* CLAUDE 2026-12-24 (lane U): release callback of b4_unpack_ex(): frees the frame copy, so that ASan reports any read
 * of the frame after the release */
static void rel_free(void *ctx) { uint8_t **p=ctx; free(*p); *p=NULL; }
static void refuse(const uint8_t *g,size_t len,uint8_t *back,size_t n,const char *what,size_t at,const char *path) {
    uint8_t *h=xmalloc(len); /* exact size, so that the sanitizer sees any read past the frame */
    memcpy(h,g,len);
    /* CLAUDE 2026-12-24 (lane U): every other frame through b4_unpack_ex() with the release (the frame freed after
     * phase 1), at the same thread counts; was b4_unpack() for every frame */
    int t=1+(int)(tried%4);
    if(!((tried/4)&1?b4_unpack_ex(h,len,back,n,t,SIZE_MAX,rel_free,&h):b4_unpack(h,len,back,n,t))) {
        fprintf(stderr,"ACCEPTED: %s at %zu, %s\n",what,at,path);
        exit(1);
    }
    tried++;
    free(h);
}
int main(int argc,char **argv) {
    int a=1;
    unsigned flips=200;
    int policy=B4_P4J; /* CLAUDE 2026-12-17 (lane E): -p */
    for(;;) {
        if(a+1<argc && !strcmp(argv[a],"-n")) { flips=(unsigned)strtoul(argv[a+1],NULL,10); a+=2; }
        else if(a+1<argc && !strcmp(argv[a],"-p")) { policy=atoi(argv[a+1]); a+=2; }
        else break;
    }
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
        size_t z=b4_pack(x,n,fr,cap,policy,1); /* CLAUDE 2026-12-17 (lane E): was B4_P4J */
        if(!z || b4_unpack(fr,z,back,n,1) || memcmp(back,x,n)) { fprintf(stderr,"round trip failed: %s\n",argv[a]); return 1; }
        /* CLAUDE 2026-12-24 (lane U): and through b4_unpack_ex() with the release at 1-4 threads (the frame freed
         * after phase 1: ASan reports any later read of it) */
        for(int t=1;t<=4;t++) {
            uint8_t *h=xmalloc(z);
            memcpy(h,fr,z);
            memset(back,0,n);
            if(b4_unpack_ex(h,z,back,n,t,SIZE_MAX,rel_free,&h) || memcmp(back,x,n) || h) {
                fprintf(stderr,"round trip with release failed (threads %d): %s\n",t,argv[a]);
                return 1;
            }
        }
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
        /* CLAUDE 2026-12-17 (lane E): every other coder byte of every column block, CRC recomputed */
        unsigned long coders=0;
        if(fr[3]==5 || fr[3]==6) { /* CLAUDE 2026-12-17 (lane R2): the P4J2 layout is now versions 5 and 6; was fr[3]==2 */
            size_t e=16;
            for(unsigned i=0;i<count;i++) {
                unsigned mode=fr[e+4];
                if(mode==1 || mode==4 || mode==6) /* COLUMN, DIFFERENCE, COPIED_COLUMN */
                    for(unsigned v=0;v<256;v++) if(v!=fr[e+7]) {
                        memcpy(g,fr,z);
                        g[e+7]=(uint8_t)v;
                        uint32_t c=kolmo_crc32c(kolmo_crc32c(kolmo_crc32c(0,g,12),g+16,z-16),x,n);
                        for(int k=0;k<4;k++) g[12+k]=(uint8_t)(c>>(8*k));
                        refuse(g,z,back,n,"coder byte",e+7,argv[a]);
                        coders++;
                    }
                e+=8+4*(size_t)fr[e+6];
            }
        }
        printf("damage_test: policy %d %s n=%zu z=%zu blocks=%u table=%zu bytes: %lu damaged frames refused "
               "(%lu of them other coder bytes)\n",policy,argv[a],n,z,count,table,tried-before,coders);
        free(x); free(fr); free(back); free(g);
    }
    return 0;
}
