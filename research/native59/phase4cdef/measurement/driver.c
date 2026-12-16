/* SPDX-License-Identifier: Apache-2.0
 * Isolated P4X1 process per cell. Only the exclusive queue owner runs
 * timed cells. Check and preparation take no clock or resource samples. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#else
#define _POSIX_C_SOURCE 200809L
#endif
#include "exchange.h"
#include "safe.h"
#include "indep.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <sys/resource.h>
#include <time.h>

_Static_assert(TRACK>=0 && TRACK<3,"track must select A, G or H");

static void require(int ok,const char *message) {
    if(!ok) { fprintf(stderr,"P4X1 cell error: %s\n",message); exit(2); }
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
static int route(const uint8_t *x,size_t n) {
    if(TRACK==0) return 4;
    return TRACK==1?f4_plan(x,n,1).arm:f4_safe_plan(x,n,1).arm;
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
    int len=snprintf(path,sizeof path,"%s.%c.p4x",argv[3],"AGH"[TRACK]);
    require(len>0 && (size_t)len<sizeof path,"prefix");
    size_t n,z=0;
    uint8_t *raw=load(argv[5],X4_MAX,&n);
    size_t cap=x4_preferred(n);
    uint8_t *y=enc?allocate(cap):load(path,x4_bound(n),&z);
    uint8_t *back=enc?NULL:allocate(n);
    int method=-2,rc=0;
    struct rusage r;
    double w=0,c=0;
    long long rss=0;
    if(timed) { w=wall(); c=cpu(&r); }
    if(enc) {
        method=route(raw,n);
        z=x4_pack(raw,n,y,cap,method,t,SIZE_MAX);
    } else rc=x4_unpack(y,z,back,n,t,SIZE_MAX);
    if(timed) {
        w=wall()-w;
        c=cpu(&r)-c;
        rss=r.ru_maxrss;
#ifndef __APPLE__
        rss*=1024;
#endif
    }
    require(!rc && z>=X4_HEADER && z<=x4_bound(n) && y[enc?cap:z]==0x39,"pipeline");
    if(enc) {
        if(!prep) {
            size_t bytes;
            uint8_t *ref=load(path,x4_bound(n),&bytes);
            require(bytes==z && !memcmp(ref,y,z),"prepared frame mismatch");
            free(ref);
        }
        back=allocate(n);
        require(!x4_unpack(y,z,back,n,1,SIZE_MAX),"verification decode");
    }
    require(back[n]==0x39 && !memcmp(raw,back,n),"restoration");
    if(!enc) method=route(raw,n);
    /* The stored tag names the block-size class, not the policy. */
    require(!y[4] || y[4]==x4_tag(method),"wrong track");
    size_t heap=enc?x4_encode_heap(raw,n,method,t,cap):x4_decode_heap(y,z,n,t);
    require(heap!=SIZE_MAX,"heap query");
    if(prep) {
        FILE *fp=fopen(path,"wbx");
        require(fp && fwrite(y,1,z,fp)==z && !fclose(fp),"fresh frame required");
    }
    if(timed)
        printf("%s\t%d\t%.9f\t%.9f\t%lld\t%zu\t1\tp4x=%s,raw=%zu,frame=%zu,heap=%zu,plan=%d,stored=%d,raw_fnv=%016" PRIx64 ",frame_fnv=%016" PRIx64 "\n",
               argv[2],t,w,c,rss,enc?z:n,TRACK==0?"A":TRACK==1?"G":"H",
               n,z,heap,method,(int)y[4]-1,indep_fnv(raw,n),indep_fnv(y,z));
    free(back); free(y); free(raw);
    return 0;
}
