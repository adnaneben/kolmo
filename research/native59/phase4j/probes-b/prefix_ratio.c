/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code (lane B). Research probe, not part of the codec (floating point is
 * used only for printing). prefix_ratio: for each 4 MiB block, the ratio of the long-copy prefilter's output to its
 * input at the prefixes n/32, n/16, n/8, n/4 and at the end, and whether the block passes frame.c's 7/8 test (PASS).
 * It is a re-implementation of reduce()'s matching loop that records the prefix ratios; it set the B3 prefix stop
 * in copy.h (31/32 at n/8).
 *   prefix_ratio FILE...
 */
#include "frame.c"
#include <stdio.h>
int main(int argc,char **argv) {
    for(int a=1;a<argc;a++) {
        FILE *f=fopen(argv[a],"rb");
        if(!f) { perror(argv[a]); return 1; }
        fseek(f,0,SEEK_END); long len=ftell(f); fseek(f,0,SEEK_SET);
        uint8_t *x=malloc(len?len:1);
        if(fread(x,1,len,f)!=(size_t)len) return 1;
        fclose(f);
        const char *base=strrchr(argv[a],'/'); base=base?base+1:argv[a];
        uint32_t *dict=malloc(DICT*4);
        for(unsigned at=0,bi=0;at<(unsigned)len;at+=LARGE,bi++) {
            unsigned n=(unsigned)len-at<LARGE?(unsigned)len-at:LARGE;
            const uint8_t *s=x+at;
            if(n<1024) continue;
            memset(dict,0,DICT*4);
            unsigned used=0,ck[4]={n/32,n/16,n/8,n/4},ci=0;
            double r[4]={0};
            for(unsigned i=0;i<n;) {
                while(ci<4 && i>=ck[ci]) { r[ci]=(double)used/i; ci++; }
                if(i>=6) {
                    unsigned h=slot_of(hash6(s+i-6)),back=dict[h];
                    dict[h]=i;
                    if(back && n-i>=MIN_COPY && s[back]==s[i]) {
                        unsigned l=1;
                        while(l<n-i && s[back+l]==s[i+l]) l++;
                        if(l>=MIN_COPY) {
                            unsigned v=l-MIN_COPY+1;
                            used+=2;
                            while(v>=128) { used++; v>>=7; }
                            i+=l;
                            continue;
                        }
                    }
                }
                used+=1+(s[i]==ESCAPE);
                i++;
            }
            printf("%-30.30s %2u %8u  %.3f %.3f %.3f %.3f  final %.3f %s\n",base,bi,n,r[0],r[1],r[2],r[3],
                   (double)used/n,used+4<=n*7/8?"PASS":"");
        }
        free(dict); free(x);
    }
    return 0;
}
