/* SPDX-License-Identifier: Apache-2.0
 * One process, one untimed operation. The caller runs the peer architecture
 * on the same input. Darwin reports process high-water RSS in bytes. */
#define _DARWIN_C_SOURCE
#include "pipeline.h"
#include "indep.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

#define VERIFY(expr) do { if (!(expr)) { fprintf(stderr, "failed on line %d\n",__LINE__); return 1; } } while (0)
int main(int argc,char **argv) {
    VERIFY(argc==5);
    int count;
    uint8_t *input=indep_make_input(argv[1],&count);
    VERIFY(input && count>0 && indep_fnv(input,count)==strtoull(argv[2],NULL,16));
    size_t n=(size_t)count,z=0;
    int enc=!strcmp(argv[3],"encode");
    VERIFY(enc || !strcmp(argv[3],"decode"));
    size_t bytes=enc?p3_auto_enc_bytes(n):p3_auto_dec_bytes(n);
    uint8_t *frame=malloc(n+P3_HEADER),*out=enc?NULL:malloc(n);
    void *work=malloc(bytes);
    VERIFY(frame && (enc || out) && work);
    if (enc) {
        VERIFY(!p3_pack(input,n,frame,n+P3_HEADER,&z,work,bytes,4,7,0));
    } else {
        FILE *f=fopen(argv[4],"rb");
        VERIFY(f);
        z=fread(frame,1,n+P3_HEADER,f);
        VERIFY(fgetc(f)==EOF && !ferror(f) && !fclose(f));
        VERIFY(!p3_unpack(frame,z,out,n,work,bytes));
    }
    struct rusage r;
    VERIFY(!getrusage(RUSAGE_SELF,&r) && r.ru_maxrss>0);
    if (enc) {
        FILE *f=fopen(argv[4],"wbx");
        VERIFY(f && fwrite(frame,1,z,f)==z && !fclose(f));
    } else VERIFY(!memcmp(input,out,n));
    printf("%zu\t%u\t%zu\t%ld\n",z,frame[2],bytes,r.ru_maxrss);
    free(input); free(frame); free(out); free(work);
}
