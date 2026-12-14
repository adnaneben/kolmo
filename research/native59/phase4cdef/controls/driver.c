/* SPDX-License-Identifier: Apache-2.0
 * Main and codec 18 controls, adapted from ../measurement/driver.c. Only the exclusive queue owner runs
 * timed cells. Check and preparation take no clock or resource samples. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#else
#define _POSIX_C_SOURCE 200809L
#endif
#include "kolmo.h"
#include "codecs/bwt_stream.h"
#include "algo/bytes.h"
#include "indep.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <sys/resource.h>
#include <time.h>

_Static_assert(TRACK==9 || TRACK==18,"track must select main or block stream");

static void require(int ok,const char *message) {
    if(!ok) { fprintf(stderr,"control cell error: %s\n",message); exit(2); }
}
static uint8_t *allocate(size_t n) {
    uint8_t *p=malloc(n+1);
    require(p!=NULL,"allocation");
    p[n]=0x39;
    return p;
}
static uint8_t *load(const char *path,size_t limit,size_t *bytes) {
    FILE *f=fopen(path,"rb");
    require(f && !fseek(f,0,SEEK_END),path);
    long n=ftell(f);
    require(n>=0 && (size_t)n<=limit && !fseek(f,0,SEEK_SET),"length");
    *bytes=(size_t)n;
    uint8_t *data=allocate(*bytes);
    require(fread(data,1,*bytes,f)==*bytes && fgetc(f)==EOF && !ferror(f) && !fclose(f),"read");
    return data;
}
static double wall(void) {
    struct timespec t;
    require(!clock_gettime(CLOCK_MONOTONIC,&t),"clock");
    return t.tv_sec+1e-9*t.tv_nsec;
}
static double cpu(struct rusage *r) {
    require(!getrusage(RUSAGE_SELF,r),"resource usage");
    return r->ru_utime.tv_sec+r->ru_stime.tv_sec+1e-6*(r->ru_utime.tv_usec+r->ru_stime.tv_usec);
}

static void decode_ok(int64_t rc,size_t n) {
    require(rc==(TRACK==9?(int64_t)n:KB_OK),"decode");
}
static int64_t decode(const uint8_t *y,size_t z,uint8_t *out,size_t n,int t) {
    return TRACK==9?kolmo_decompress(y,z,out,n,t):kolmo_bwt_decompress(y,z,out,(int)n,t);
}
int main(int argc,char **argv) {
    require(argc==6,"prep|check|run x4_enc|x4_dec PREFIX T RAW");
    int prep=!strcmp(argv[1],"prep"),timed=!strcmp(argv[1],"run");
    int enc=!strcmp(argv[2],"x4_enc");
    require((prep || timed || !strcmp(argv[1],"check")) &&
            (enc || (!prep && !strcmp(argv[2],"x4_dec"))),"mode");
    const char *gate=getenv("KOLMO_P4X_CLAUDE");
    if(timed) require(gate && !strcmp(gate,"1"),"exclusive controller opt-in required");
#ifdef __APPLE__
    if(!timed) require(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0) &&
                       qos_class_self()==QOS_CLASS_BACKGROUND,"background QoS");
#endif
    const char *teams[]={"1","2","4","8","10","16"};
    int t=0;
    for(size_t i=0;i<sizeof teams/sizeof *teams;i++) if(!strcmp(argv[4],teams[i])) t=atoi(teams[i]);
    require(t && (!prep || t==1),"threads");
    char path[4096];
    const char *arm=TRACK==9?"M":"C";
    int len=snprintf(path,sizeof path,"%s.%s.%s",argv[3],arm,TRACK==9?"kolmo":"block");
    require(len>0 && (size_t)len<sizeof path,"prefix");
    size_t n,z=0;
    uint8_t *raw=load(argv[5],128u<<20,&n);
    require(n>=2,"matched controls need at least two bytes");
    kolmo_params p={0};
    const kolmo_bwt_params bwt=KOLMO_BWT_DEFAULTS;
    if(TRACK==9) require(kolmo_params_for_level(9,&p)==0,"main level");
    p.threads=t;
    size_t cap=TRACK==9?kolmo_bound(n,&p):2*n+1024;
    require(cap>0 && cap<=2*n+(32u<<20),"bound");
    uint8_t *y=enc?allocate(cap):load(path,cap,&z);
    uint8_t *back=enc?NULL:allocate(n);
    int64_t rc;
    struct rusage r;
    double w=0,c=0;
    long long rss=0;
    if(timed) { w=wall(); c=cpu(&r); }
    if(enc) {
        rc=TRACK==9?kolmo_compress(raw,n,y,cap,&p):
                    kolmo_bwt_compress(raw,y,cap,(int)n,&bwt,t);
    } else rc=decode(y,z,back,n,t);
    if(timed) {
        w=wall()-w;
        c=cpu(&r)-c;
        rss=r.ru_maxrss;
#ifndef __APPLE__
        rss*=1024;
#endif
    }
    require(y[enc?cap:z]==0x39,"capacity");
    if(enc) {
        if(TRACK==18 && rc==KB_NOT_COMPRESSIBLE && prep) {
            fprintf(stderr,"codec 18 declined: -3 (no timed block cells)\n");
            free(y); free(raw);
            return 77;
        }
        require(rc>0 && (size_t)rc<=cap,"encode");
        z=(size_t)rc;
        if(!prep) {
            size_t bytes;
            uint8_t *ref=load(path,cap,&bytes);
            require(bytes==z && !memcmp(ref,y,z),"prepared frame mismatch");
            free(ref);
        }
        back=allocate(n);
        decode_ok(decode(y,z,back,n,1),n);
    } else decode_ok(rc,n);
    require(back[n]==0x39 && !memcmp(raw,back,n),"restoration");
    if(prep) {
        FILE *fp=fopen(path,"wbx");
        require(fp && fwrite(y,1,z,fp)==z && !fclose(fp),"fresh frame required");
    }
    if(timed)
        printf("%s\t%d\t%.9f\t%.9f\t%lld\t%zu\t1\tp4x=%s,raw=%zu,frame=%zu,raw_fnv=%016" PRIx64 ",frame_fnv=%016" PRIx64 "\n",
               argv[2],t,w,c,rss,enc?z:n,arm,n,z,indep_fnv(raw,n),indep_fnv(y,z));
    free(back); free(y); free(raw);
    return 0;
}
