/* SPDX-License-Identifier: Apache-2.0
 * Private, serial, disjoint buffers. The Cmono subset is specified in PLAN.md.
 * No frame registration. Failure never writes to the command's output.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

typedef unsigned char Byte;
enum { MAX_BUF = 1 << 20 };
size_t h4b_enc(const Byte *,size_t,Byte *,size_t);
int h4b_dec(const Byte *,size_t,Byte *,size_t);

static int signed8(int value) {
    unsigned r = (unsigned)value & 255;
    return r >= 128 ? (int)r - 256 : (int)r;
}

static int predictor(const Byte *cur, const Byte *prev, int i, int w, int mode) {
    static const signed char dx[] = {0,0,0,-1,1,-2,2,-4,4};
    int x = i % w;
    if (mode == 1) return prev[i];
    if (mode >= 3) {
        int u = x + dx[mode];
        return prev[i - x + (u < 0 ? 0 : u >= w ? w - 1 : u)];
    }
    int left = x ? i-1 : i-w;
    int above = i >= w ? i-w : left;
    int corner = x && i >= w ? above-1 : above;
    int a = left < 0 ? 0 : cur[left];
    int b = above < 0 ? 0 : cur[above];
    int c = corner < 0 ? 0 : cur[corner];
    if (mode == 2) {
        if (left >= 0) a = signed8(a - prev[left]);
        if (above >= 0) b = signed8(b - prev[above]);
        if (corner >= 0) c = signed8(c - prev[corner]);
    }
    int lo = a < b ? a : b, hi = a + b - lo;
    int d = a+b-c;
    return (mode == 2 ? prev[i] : 0) + (d < lo ? lo : d > hi ? hi : d);
}

static int choose(const Byte *cur,const Byte *prev,int w,int first,int end,int ext) {
    if (!prev) return 0;
    int best = 0, low = INT32_MAX, base = 0;
    for (int k=0; k<(ext ? 9 : 3); ++k) {
        int cost=0;
        for (int j=first; j<end; ++j)
            cost += abs(signed8(cur[j]-predictor(cur,prev,j,w,k)));
        if (cost<low && (k<3 || 8*cost <= 7*base)) { best=k; low=cost; }
        if (k==2) base=low;
    }
    return best;
}

static int decimal(const Byte **ptr,const Byte *stop) {
    int x = 0;
    while (*ptr < stop && **ptr >= '0' && **ptr <= '9') {
        x = 10*x + *(*ptr)++ - '0';
        if (x > 65535) return -1;
    }
    return x;
}
static int take(const Byte **ptr, const Byte *stop, const char *s) {
    size_t n = strlen(s);
    if ((size_t)(stop-*ptr) < n || memcmp(*ptr,s,n)) return 0;
    *ptr += n;
    return 1;
}

static size_t residual(const Byte *src,size_t n,Byte *dst,size_t cap,int inverse,int ext) {
    if (n < 32 || n>MAX_BUF) return 0;
    const Byte *head = src+(inverse?4:0), *stop = src+n, *p=head;
    if (!take(&p,stop,"YUV4MPEG2 W")) return 0;
    int w=decimal(&p,stop);
    if (w<1 || w>256 || !take(&p,stop," H")) return 0;
    int h=decimal(&p,stop);
    if (h<1 || h>128 || !take(&p,stop," F") || decimal(&p,stop)<1 ||
        !take(&p,stop,":") || decimal(&p,stop)<1 || !take(&p,stop," Ip A1:1 Cmono\n")) return 0;
    size_t header=(size_t)(p-head), pixels=(size_t)(w*h), strips=(size_t)((h+15)/16);
    size_t chunk=pixels+6+(inverse?strips:0);
    size_t nf=(size_t)(stop-p)/chunk;
    if (nf<1 || nf>24 || (size_t)(stop-p)%chunk) return 0;
    size_t rows=header+6*nf, raw=rows+pixels*nf, layout=raw+4+nf*strips;
    size_t result=inverse?raw:layout;
    if (result>cap) return 0;
    if (inverse) {
        for (unsigned j=0;j<4;++j) if (src[j]!=(Byte)(rows>>(8*j))) return 0;
        memcpy(dst,head,header);
    } else {
        for (unsigned j=0;j<4;++j) dst[j]=(Byte)(rows>>(8*j));
        memcpy(dst+4,head,header);
    }
    for (size_t f=0;f<nf;++f) {
        size_t marker=header+f*(pixels+6), packed=4+header+f*6;
        const Byte *line=src+(inverse?packed:marker);
        if (memcmp(line,"FRAME\n",6)) return 0;
        memcpy(dst+(inverse?marker:packed),line,6);
        size_t start=marker+6, base=4+rows+nf*strips+f*pixels;
        const Byte *cur=(inverse?dst:src)+start;
        const Byte *prev=f?cur-pixels-6:NULL;
        for (size_t s=0;s<strips;++s) {
            size_t flag=4+rows+f*strips+s;
            int i=(int)s*w*16, end=i+w*16;
            if (end>w*h) end=w*h;
            int mode=inverse ? src[flag] : choose(cur,prev,w,i,end,ext);
            if ((!f && mode) || mode>(ext?8:2)) return 0;
            if (!inverse) dst[flag]=(Byte)mode;
            for (;i<end;++i) {
                int estimate=predictor(cur,prev,i,w,mode);
                if (inverse) {
                    int z=src[base+i];
                    dst[start+i]=(Byte)(estimate+((z&1)?-(z+1)/2:z/2));
                } else {
                    int r=signed8(cur[i]-estimate);
                    dst[base+i]=(Byte)(r<0?-2*r-1:2*r);
                }
            }
        }
    }
    return result;
}

static Byte input[MAX_BUF], output[MAX_BUF];
int main(int argc,char **argv) {
#ifdef __APPLE__
    if (pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0) || qos_class_self()!=QOS_CLASS_BACKGROUND) return 9;
#endif
    if (argc != 3) return 2;
    size_t n=fread(input,1,MAX_BUF,stdin), cap=strtoul(argv[2],NULL,10), z=0;
    if (!cap || cap>MAX_BUF || fgetc(stdin)!=EOF || ferror(stdin)) return 2;
    if (!strcmp(argv[1],"hb1")) z=h4b_enc(input,n,output,cap);
    else if (!strcmp(argv[1],"unhb1")) z=h4b_dec(input,n,output,cap)?0:cap;
    else if (strlen(argv[1])==2 && strchr("ed",argv[1][0]) && strchr("01",argv[1][1]))
        z=residual(input,n,output,cap,argv[1][0]=='d',argv[1][1]=='1');
    else return 2;
    if (!z || z>cap) return 3;
    return fwrite(output,1,z,stdout)==z && !fflush(stdout)?0:4;
}
