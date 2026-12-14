/* SPDX-License-Identifier: Apache-2.0
 * Research adapter. Only the owner of the exclusive queue uses run.
 * Input staging, comparison and recovery checks are outside the interval. */
#ifdef __APPLE__
/* Darwin hides rusage.ru_maxrss in the strict POSIX namespace. */
#define _DARWIN_C_SOURCE 1
#else
#define _POSIX_C_SOURCE 200809L
#endif
#include "frame.h"
#include "indep.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
static void require(int ok,const char *s) {
    if(!ok) { fprintf(stderr,"%s\n",s); exit(2); }
}
static uint8_t *load(const char *path,size_t limit,size_t *len) {
    FILE *f=fopen(path,"rb");
    require(f && !fseek(f,0,SEEK_END),"input");
    long l=ftell(f);
    require(l>=0 && (uint64_t)l<=limit,"input size");
    rewind(f);
    *len=(size_t)l;
    uint8_t *x=malloc(*len+1);
    require(x && fread(x,1,*len,f)==*len && fgetc(f)==EOF && !ferror(f) && !fclose(f),"read");
    return x;
}
static double wall(void) {
    struct timespec t;
    require(!clock_gettime(CLOCK_MONOTONIC,&t),"clock");
    return (double)t.tv_sec+1e-9*t.tv_nsec;
}
static double cpu(struct rusage *s) {
    require(!getrusage(RUSAGE_SELF,s),"usage");
    return s->ru_utime.tv_sec+s->ru_stime.tv_sec+
        1e-6*(s->ru_utime.tv_usec+s->ru_stime.tv_usec);
}
int main(int argc,char **argv) {
    require(argc==7,"prep|check|run enc|dec POLICY T RAW FRAME");
    int prep=!strcmp(argv[1],"prep"),measure=!strcmp(argv[1],"run"),enc=!strcmp(argv[2],"enc");
    require((prep || measure || !strcmp(argv[1],"check")) &&
            (enc || (!prep && !strcmp(argv[2],"dec"))),"operation");
    require(strlen(argv[3])==1 && argv[3][0]>='0' && argv[3][0]<='5',"policy");
    int p=argv[3][0]-'0',t=0;
    const char *teams[]={"1","2","4","8","10","16"};
    for(int i=0;i<6;i++) if(!strcmp(argv[4],teams[i])) t=atoi(teams[i]);
    require(t && (!prep || t==1),"threads");
    size_t n,z=0;
    uint8_t *raw=load(argv[5],B4_MAX,&n);
    size_t cap=b4_bound(n);
    uint8_t *frame=enc?malloc(cap):load(argv[6],cap,&z);
    uint8_t *out=malloc(n+1);
    require(frame && out,"buffers");
    struct rusage r;
    double w=0,c=0;
    if(measure) { w=wall(); c=cpu(&r); }
    int rc=0;
    if(enc) z=b4_pack(raw,n,frame,cap,p,t);
    else rc=b4_unpack(frame,z,out,n,t);
    long long peak=0;
    if(measure) {
        c=cpu(&r)-c; w=wall()-w; peak=r.ru_maxrss;
#ifndef __APPLE__
        peak*=1024;
#endif
    }
    require(z && z<=cap && !rc,"codec");
    if(enc && !prep) {
        size_t expected;
        uint8_t *ref=load(argv[6],cap,&expected);
        require(z==expected && !memcmp(frame,ref,z),"frame mismatch");
        free(ref);
    }
    if(enc) require(!b4_unpack(frame,z,out,n,1),"check decode");
    require(!memcmp(out,raw,n),"restore mismatch");
    if(prep) {
        FILE *f=fopen(argv[6],"wbx");
        require(f && fwrite(frame,1,z,f)==z && !fclose(f),"fresh frame required");
    }
    if(measure) printf("p4b_%s\t%d\t%.9f\t%.9f\t%lld\t%zu\t1\tpolicy=%d,raw=%zu,frame=%zu,fnv=%016llx\n",
        argv[2],t,w,c,peak,enc?z:n,p,n,z,(unsigned long long)indep_fnv(frame,z));
    free(frame); free(raw); free(out);
    return 0;
}
