/* SPDX-License-Identifier: Apache-2.0
 * Both sides insert only token starts. A hash collision can cost a match
 * but cannot change its meaning. Source positions are always in the past. */
#ifndef KOLMO_P4B_COPY_H
#define KOLMO_P4B_COPY_H
#include <stdint.h>
#include <stdlib.h>
enum { DICT=1<<17, MIN_COPY=64, ESCAPE=253 };
static unsigned slot(const uint8_t *s) {
    uint32_t a=0;
    for(unsigned k=0;k<6;k++) a=(a<<5)+a+s[k];
    return (a*UINT32_C(2654435761))>>15;
}
static unsigned reduce(const uint8_t *x,unsigned n,uint8_t *z,uint32_t *dict) {
    unsigned used=0;
    for(unsigned i=0;i<n;) {
        if(n-used<6) return 0;
        if(i>=6) {
            unsigned h=slot(x+i-6),back=dict[h];
            dict[h]=i;
            if(back && n-i>=MIN_COPY && x[back]==x[i]) {
                unsigned len=1;
                while(len<n-i && x[back+len]==x[i+len]) len++;
                if(len>=MIN_COPY) {
                    z[used++]=ESCAPE;
                    unsigned v=len-MIN_COPY+1;
                    while(v>=128) { z[used++]=(uint8_t)(128|(v&127)); v>>=7; }
                    z[used++]=(uint8_t)v;
                    i+=len;
                    continue;
                }
            }
        }
        z[used++]=x[i];
        if(x[i++]==ESCAPE) z[used++]=0;
    }
    return used;
}
static int expand(const uint8_t *z,unsigned m,uint8_t *x,unsigned n,uint32_t *dict) {
    unsigned i=0;
    for(unsigned at=0;at<m;) {
        if(i>=n) return -1;
        unsigned back=0;
        if(i>=6) {
            unsigned h=slot(x+i-6);
            back=dict[h];
            dict[h]=i;
        }
        unsigned c=z[at++];
        if(c!=ESCAPE) { x[i++]=(uint8_t)c; continue; }
        if(at==m) return -1;
        if(!z[at]) { at++; x[i++]=ESCAPE; continue; }
        if(!back || back>=i) return -1;
        unsigned v=0,shift=0,last;
        do {
            if(at==m || shift>21) return -1;
            last=z[at++];
            v|=(last&127)<<shift;
            shift+=7;
        } while(last&128);
        if(!last || v+MIN_COPY-1>n-i) return -1;
        for(unsigned j=0;j<v+MIN_COPY-1;j++) x[i++]=x[back++];
    }
    return i==n?0:-1;
}
#endif
