/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
typedef unsigned char u8;
#define DECL(a) size_t h4##a##_enc(const u8*,size_t,u8*,size_t); \
                int h4##a##_dec(const u8*,size_t,u8*,size_t)
DECL(b); DECL(c); DECL(d); DECL(e);
#ifdef WITH_J
DECL(j);
#endif
int main(int argc, char **argv) {
#ifdef __APPLE__
    if (pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0)) return 2;
#endif
    if (argc!=4) return 2;
    size_t n=strtoul(argv[2],NULL,10), z=strtoul(argv[3],NULL,10);
    if (n>(128u<<20) || z>2*n+4096) return 2;
    size_t len=z?z:n, cap=z?n:2*n+4096;
    u8 *x=malloc(len+1), *y=malloc(cap+1);
    if (!x||!y||fread(x,1,len,stdin)!=len||fgetc(stdin)!=EOF) return 3;
    x[len]=y[cap]=181;
    size_t m=0;
#define ARM(k,id) case id: if (z) { if(h4##k##_dec(x,z,y,n)) return 4; m=n; } \
                else m=h4##k##_enc(x,n,y,cap); break
    switch(argv[1][0]){
        ARM(b,'b'); ARM(c,'c'); ARM(d,'d'); ARM(e,'e');
#ifdef WITH_J
        ARM(j,'j');
#endif
        default: return 2;
    }
    int bad=x[len]!=181 || y[cap]!=181 || m>cap || fwrite(y,1,m,stdout)!=m;
    free(x); free(y);
    return bad;
}
