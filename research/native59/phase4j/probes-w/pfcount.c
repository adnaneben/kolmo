/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane W): new file, not Codex code. Counters of the copy prefilter (copy.h), for lane W's step 0
 * (lanes/W.md). For each FILE, cut into the encoder's blocks (one block up to 64 MiB, else two equal halves; lane L's
 * noise split of 32-64 MiB inputs is not modelled), it runs a COUNTING COPY of reduce_step()'s loop with the frame's
 * arguments for a trial block (cap = n*7/8-4; check = n/8 for blocks of at least 256 KiB, B3; no pause, so lane B's
 * B2 is not modelled) and checks that its result and output equal reduce_until()'s from ../copy.h byte for byte.
 * It prints per block: positions visited, slot candidates (back != 0), tag hits, 8-byte checks passed, copies,
 * copied bytes, literals, escapes, the result (1 done, -1 gave up) and the position where the loop stopped; then,
 * when the block was reduced, it decodes the stream with a counting copy of expand() (checked against expand()) and
 * prints the copies by distance class (1, 2-7, 8-15, 16-63, >= 64) with their bytes.
 * Build: cc -O2 -I.. pfcount.c -o pfcount.   Usage: pfcount FILE... */
#include "copy.h"
#include <stdio.h>
#include <string.h>
typedef struct { unsigned long long pos,cand,tag,chk8,copies,cbytes,lit,esc; } PC;
static int cnt_reduce(const uint8_t *x,unsigned n,uint8_t *z,uint32_t *dict,unsigned cap,unsigned check,unsigned *out,
                      unsigned *stop,PC *pc) {
    unsigned i=0,used=0;
    uint32_t a=0;
    int valid=0,tags=n<=(1u<<TAG_SHIFT);
    uint32_t pmask=tags?(1u<<TAG_SHIFT)-1:UINT32_MAX;
    for(;i<n;) {
        if(n-used<6 || used>cap) { *stop=i; return -1; }
        if(i>=check) { if((uint64_t)used*32>(uint64_t)i*31) { *stop=i; return -1; } check=UINT32_MAX; }
        pc->pos++;
        if(i>=6) {
            if(!valid) { a=hash6(x+i-6); valid=1; }
            unsigned h=slot_of(a);
            uint32_t e=dict[h],t=tags && n-i>=MIN_COPY?tag64(x+i):0;
            dict[h]=i|t;
            unsigned back=e&pmask;
            if(back && n-i>=MIN_COPY) {
                pc->cand++;
                if((e&~pmask)==t) {
                    pc->tag++;
                    if(ld64(x+back+MIN_COPY-8)==ld64(x+i+MIN_COPY-8) && x[back]==x[i]) {
                        pc->chk8++;
                        unsigned len=match_len(x+back,x+i,n-i);
                        if(len>=MIN_COPY) {
                            z[used++]=ESCAPE;
                            unsigned v=len-MIN_COPY+1;
                            while(v>=128) { z[used++]=(uint8_t)(128|(v&127)); v>>=7; }
                            z[used++]=(uint8_t)v;
                            i+=len; valid=0; pc->copies++; pc->cbytes+=len;
                            continue;
                        }
                    }
                }
            }
        }
        pc->lit++;
        z[used++]=x[i];
        if(x[i]==ESCAPE) { z[used++]=0; pc->esc++; }
        if(valid) a=roll6(a,x[i-6],x[i]);
        i++;
    }
    *stop=i; *out=used;
    return 1;
}
static unsigned long long dcop[5],dbyt[5];
static int cnt_expand(const uint8_t *z,unsigned m,uint8_t *x,unsigned n,uint32_t *dict) {
    unsigned i=0; uint32_t a=0; int valid=0;
    for(unsigned at=0;at<m;) {
        if(i>=n) return -1;
        unsigned back=0;
        if(i>=6) { if(!valid) { a=hash6(x+i-6); valid=1; } unsigned h=slot_of(a); back=dict[h]; dict[h]=i; }
        unsigned c=z[at++];
        if(c!=ESCAPE) { x[i]=(uint8_t)c; if(valid) a=roll6(a,x[i-6],x[i]); i++; continue; }
        if(at==m) return -1;
        if(!z[at]) { at++; x[i]=ESCAPE; if(valid) a=roll6(a,x[i-6],x[i]); i++; continue; }
        if(!back || back>=i) return -1;
        unsigned v=0,shift=0,last;
        do { if(at==m || shift>21) return -1; last=z[at++]; v|=(last&127)<<shift; shift+=7; } while(last&128);
        if(!last || v+MIN_COPY-1>n-i) return -1;
        unsigned d=i-back,k=d==1?0:d<8?1:d<16?2:d<64?3:4;
        dcop[k]++; dbyt[k]+=v+MIN_COPY-1;
        for(unsigned j=0;j<v+MIN_COPY-1;j++) x[i++]=x[back++];
        valid=0;
    }
    return i==n?0:-1;
}
int main(int argc,char **argv) {
    uint32_t *d1=malloc(DICT*4),*d2=malloc(DICT*4);
    for(int f=1;f<argc;f++) {
        FILE *fp=fopen(argv[f],"rb");
        if(!fp) { perror(argv[f]); return 1; }
        fseek(fp,0,SEEK_END); long len=ftell(fp); fseek(fp,0,SEEK_SET);
        uint8_t *buf=malloc((size_t)len+1);
        if(fread(buf,1,(size_t)len,fp)!=(size_t)len) return 1;
        fclose(fp);
        unsigned blocks=len>(1L<<26)?2:1;
        for(unsigned b=0;b<blocks;b++) {
            unsigned n=(unsigned)(blocks==1?len:(b?len-(len+1)/2:(len+1)/2));
            const uint8_t *x=buf+(b?(len+1)/2:0);
            if(n<1024) { printf("%s b%u n %u: below 1024, no prefilter\n",argv[f],b,n); continue; }
            uint8_t *z1=malloc(n+16),*z2=malloc(n+16),*o1=malloc(n),*o2=malloc(n);
            unsigned cap=n*7/8-4,check=n>=(1u<<18)?n/8:UINT32_MAX,out=0,stop=0;
            PC pc; memset(&pc,0,sizeof pc);
            memset(d1,0,DICT*4); memset(d2,0,DICT*4);
            int r=cnt_reduce(x,n,z1,d1,cap,check,&out,&stop,&pc);
            unsigned ref=reduce_until(x,n,z2,d2,cap,check);
            if((r==1?out:0)!=ref || (ref && memcmp(z1,z2,ref))) { printf("MISMATCH %s\n",argv[f]); return 2; }
            printf("%s b%u n %u result %d stop %u out %u | pos %llu cand %llu tag %llu chk8 %llu copies %llu cbytes %llu lit %llu esc %llu\n",
                   argv[f],b,n,r,stop,r==1?out:0,pc.pos,pc.cand,pc.tag,pc.chk8,pc.copies,pc.cbytes,pc.lit,pc.esc);
            if(r==1) {
                memset(d1,0,DICT*4); memset(d2,0,DICT*4); memset(dcop,0,sizeof dcop); memset(dbyt,0,sizeof dbyt);
                if(cnt_expand(z1,out,o1,n,d1) || expand(z1,out,o2,n,d2) || memcmp(o1,x,n) || memcmp(o2,x,n)) { printf("EXPAND MISMATCH\n"); return 2; }
                printf("  expand: d=1 %llu/%llu  d2-7 %llu/%llu  d8-15 %llu/%llu  d16-63 %llu/%llu  d>=64 %llu/%llu (copies/bytes)\n",
                       dcop[0],dbyt[0],dcop[1],dbyt[1],dcop[2],dbyt[2],dcop[3],dbyt[3],dcop[4],dbyt[4]);
            }
            free(z1); free(z2); free(o1); free(o2);
        }
        free(buf);
    }
    return 0;
}
