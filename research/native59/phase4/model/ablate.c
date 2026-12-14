/* SPDX-License-Identifier: Apache-2.0
 * Untimed block coder comparisons. Price the common envelope separately. */
#include "lagans.h"
#include "krange/krange.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv)
{
    if (argc!=2) return 2;
    FILE *fp=fopen(argv[1],"rb");
    if (!fp || fseek(fp,0,SEEK_END)) return 3;
    size_t n=(size_t)ftell(fp);
    if (!n || n>(1u<<27) || fseek(fp,0,SEEK_SET)) return 4;
    size_t cap=2*n+1024;
    uint8_t *x=malloc(n),*p=malloc(n),*buf=malloc(cap),*y=malloc(n);
    if (!x || !p || !buf || !y || fread(x,1,n,fp)!=n || fclose(fp)) return 5;
    unsigned id=p4_lag(x,n), d=(id&15)?1u<<((id&15)-1):0;
    for (size_t i=0;i<n;i++) p[i]=(uint8_t)(x[i]-p4_prediction(x,i,id));
    size_t k;
    printf("%u\t%u",d,id);
    for (unsigned r=0;r<2;r++) {
        int rc=r?krange_encode(p,n,buf,cap,&k):krans_encode(p,n,buf,cap,&k);
        if (rc || (r?krange_decode(buf,k,y,n):krans_decode(buf,k,y,n))) return 6;
        if (d) for (size_t i=d;i<n;i++) y[i]=(uint8_t)(y[i]+p4_prediction(y,i,id));
        if (memcmp(x,y,n)) return 7;
        printf("\t%zu",k+1+!!(id&32));
    }
    for (unsigned r=0;r<3;r++) {
        if (p4_ans_fixed(x,n,buf,cap,&k,r?id:0,r==1?1:4) ||
            p4_ans_decode(buf,k,y,n) || memcmp(x,y,n)) return 8;
        printf("\t%zu",k);
    }
    puts("");
    free(x); free(p); free(buf); free(y);
}
