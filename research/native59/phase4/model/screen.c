/* SPDX-License-Identifier: Apache-2.0
 * Untimed, single block. Print the full frame after verifying it. */
#include "../../phase3/pipeline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv) {
    if (argc!=3) return 2;
    FILE *fp=fopen(argv[1],"rb");
    if (!fp || fseek(fp,0,SEEK_END)) return 3;
    size_t n=(size_t)ftell(fp);
    if (!n || n>P3_LIMIT || fseek(fp,0,SEEK_SET)) return 4;
    unsigned filter=argv[2][0]=='i'?0:4;
    size_t e=filter?p3_auto_enc_bytes(n):p3_enc_bytes(n);
    size_t d=filter?p3_auto_dec_bytes(n):p3_dec_bytes(n);
    uint8_t *x=malloc(n),*y=malloc(n+24),*z=malloc(n);
    void *w=malloc(e);
    size_t len;
    if (!x || !y || !z || !w || fread(x,1,n,fp)!=n || fclose(fp)) return 5;
    if (!strcmp(argv[2],"cross")) {
        len=fread(y,1,n+24,stdin);
        if (fgetc(stdin)!=EOF || ferror(stdin)) return 6;
    } else if (p3_pack(x,n,y,n+24,&len,w,e,filter,7,0)) return 6;
    free(w); w=malloc(d);
    if (!w || p3_unpack(y,len,z,n,w,d) || memcmp(z,x,n)) return 7;
    if (fwrite(y,1,len,stdout)!=len) return 8;
    free(x); free(y); free(z); free(w);
}
