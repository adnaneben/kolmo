/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-23 (lane SF): copied from research/native59/phase4j/verify-s/damage_rows.c on the local branch
 * claude/p4j-s-verify (lane S's equivalence check, its test 5b), unchanged but for this paragraph and the
 * DAMAGE_ROWS_MARK switch below, as a permanent test: build.sh damage runs it under ASan+UBSan. Not codec code.
 * CLAUDE 2026-12-23 (lane S-verify, equiv): test only. Damaged SAMPLED ROWS, decoded at one thread (the only count
 * that takes lane S's mask_walk()) and at four. Why: damage_test.c decodes damage at 1 + (tried % 4) threads, and
 * its header/table bit flips fall on every other step, so for a given file they meet only two of the four thread
 * counts (for img8__hubble in build.sh damage's file order: 2 and 4, never 1); its random payload damage is
 * mostly refused by the column decoder before the inverse. Here every stored row of every column block gets:
 * each single-bit flip that keeps it in 1..m (the frame's own range check refuses the others), +-1, a random
 * value in 1..m, a swap with the next row, and the primary row's value; the frame's CRC is recomputed over the
 * damaged frame and the ORIGINAL input (as damage_test does for coder bytes), so only the inverse's own verdict can
 * make b4_unpack() fail before the CRC of the output does. Every such frame must be refused (if one were accepted,
 * the bytes would also be compared). Meant for ASan+UBSan (damage_s.sh rows).
 *   damage_rows -p POLICY FILE...    */
#include "frame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
uint32_t kolmo_crc32c(uint32_t crc,const void *buf,size_t len);
static uint64_t st=UINT64_C(0x5EED20261223);
static uint64_t rnd(void) {
    uint64_t z=(st+=UINT64_C(0x9E3779B97F4A7C15));
    z=(z^(z>>30))*UINT64_C(0xBF58476D1CE4E5B9);
    z=(z^(z>>27))*UINT64_C(0x94D049BB133111EB);
    return z^(z>>31);
}
static uint32_t rd32(const uint8_t *p) { return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static void wr32(uint8_t *p,uint32_t v) { for(int k=0;k<4;k++) p[k]=(uint8_t)(v>>(8*k)); }
static unsigned long tried,refused1,refused4,accepted;
static void one(const uint8_t *g,size_t z,const uint8_t *x,size_t n,uint8_t *back,const char *what,const char *path) {
    uint8_t *h=malloc(z);
    memcpy(h,g,z);
    uint32_t c=kolmo_crc32c(kolmo_crc32c(kolmo_crc32c(0,h,12),h+16,z-16),x,n);
    wr32(h+12,c);
    for(int t=1;t<=4;t+=3) {
        /* marker: the instrumented build's MW lines that follow are this decode's. CLAUDE 2026-12-23 (lane SF): only
         * with DAMAGE_ROWS_MARK set (build.sh damage keeps stderr for sanitizer reports) */
        if(t==1 && getenv("DAMAGE_ROWS_MARK")) fprintf(stderr,"D1 %s\n",what);
        int rc=b4_unpack(h,z,back,n,t);
        tried++;
        if(rc) { if(t==1) refused1++; else refused4++; }
        else { accepted++; fprintf(stderr,"ACCEPTED (%s) threads=%d %s, output %s\n",what,t,path,memcmp(back,x,n)?"WRONG":"exact"); }
    }
    free(h);
}
int main(int argc,char **argv) {
    int a=1,policy=9;
    if(a+1<argc && !strcmp(argv[a],"-p")) { policy=atoi(argv[a+1]); a+=2; }
    for(;a<argc;a++) {
        FILE *f=fopen(argv[a],"rb");
        if(!f) { perror(argv[a]); return 2; }
        fseek(f,0,SEEK_END); size_t n=(size_t)ftell(f); fseek(f,0,SEEK_SET);
        uint8_t *x=malloc(n),*back=malloc(n);
        if(fread(x,1,n,f)!=n) return 2;
        fclose(f);
        size_t cap=b4_bound(n);
        uint8_t *fr=malloc(cap),*g=malloc(cap);
        size_t z=b4_pack(x,n,fr,cap,policy,4);
        if(!z || b4_unpack(fr,z,back,n,1) || memcmp(back,x,n)) { fprintf(stderr,"round trip failed\n"); return 1; }
        uint32_t block=rd32(fr+8);
        unsigned count=block?(unsigned)((n+block-1)/block):0;
        unsigned long before=tried,rows=0;
        size_t e=16,pay=16;
        for(unsigned q=0;q<count;q++) pay+=8+4*(size_t)fr[pay+6]; /* payloads follow the table, in block order */
        for(unsigned i=0;i<count;i++) {
            unsigned mode=fr[e+4],R=fr[e+6];
            size_t raw=n-(size_t)i*block<block?n-(size_t)i*block:block;
            /* column length m: the block, or COPIED_COLUMN's (mode 6) stored length, its payload's first 4 bytes */
            size_t m=mode==6?rd32(fr+pay):raw;
            pay+=rd32(fr+e);
            for(unsigned k=0;k<R;k++) {
                size_t at=e+8+4*(size_t)k;
                uint32_t v=rd32(fr+at);
                char what[96];
                rows++;
                for(int bit=0;bit<32;bit++) {
                    uint32_t w=v^(1u<<bit);
                    if(!w || w>m) continue;
                    memcpy(g,fr,z); wr32(g+at,w);
                    snprintf(what,sizeof what,"block %u row %u bit %d",i,k,bit); one(g,z,x,n,back,what,argv[a]);
                }
                uint32_t alt[4]={v>1?v-1:v+1,v<m?v+1:v-1,(uint32_t)(1+rnd()%m),rd32(fr+e+8)};
                for(int q=0;q<4;q++) {
                    if(alt[q]==v || !alt[q] || alt[q]>m) continue;
                    memcpy(g,fr,z); wr32(g+at,alt[q]);
                    snprintf(what,sizeof what,"block %u row %u alt %d",i,k,q); one(g,z,x,n,back,what,argv[a]);
                }
                if(k+1<R && rd32(fr+at+4)!=v) {
                    memcpy(g,fr,z); wr32(g+at,rd32(fr+at+4)); wr32(g+at+4,v);
                    snprintf(what,sizeof what,"block %u rows %u,%u swapped",i,k,k+1); one(g,z,x,n,back,what,argv[a]);
                }
            }
            e+=8+4*(size_t)R;
        }
        printf("damage_rows: policy %d %s n=%zu z=%zu blocks=%u rows=%lu: %lu damaged decodes\n",policy,argv[a],n,z,count,
               rows,tried-before);
        free(x); free(back); free(fr); free(g);
    }
    printf("damage_rows: total %lu decodes: refused %lu at 1 thread, %lu at 4; accepted %lu\n",tried,refused1,refused4,accepted);
    return accepted?1:0;
}
