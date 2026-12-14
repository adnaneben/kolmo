/* SPDX-License-Identifier: Apache-2.0 */
#include "frame.h"
#include "indep.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned caps,flips,passed,modes;
static const int team[]={1,2,4,8,10,16};
static void check(const char *spec,int p,int full) {
    int n;
    uint8_t *x=indep_make_input(spec,&n);
    if(!strcmp(spec,"smooth")) {
        n=32768; x=malloc(n);
        assert(x);
        uint64_t seed=31415;
        for(int i=0;i<n;i++) x[i]=(uint8_t)(20+(i>>6)%200+indep_splitmix(&seed)%17);
    }
    size_t b=b4_bound(n);
    uint8_t *f=malloc(b),*d=malloc(n+1);
    assert(x && f && d);
    size_t z=b4_pack(x,n,f,b,p,1);
    assert(z && z<=b);
    int step=p==B4_SMALL?1<<20:1<<22;
    for(int i=0;i<n;i+=step) modes|=1u<<f[19+8*(i/step)];
    d[n]=13;
    uint8_t *exact=malloc(z),*shorter=malloc(z-1);
    assert(exact && shorter);
    if(!full) {
        assert(!b4_pack(x,n,shorter,z-1,p,4));
        caps++;
        for(unsigned k=0;k<80;k++) {
            unsigned byte=(unsigned)((k*137u+11u)%z);
            f[byte]^=(uint8_t)(1u<<(k%8));
            assert(b4_unpack(f,z,d,n,1) && d[n]==13);
            f[byte]^=(uint8_t)(1u<<(k%8));
            flips++;
        }
        assert(b4_unpack(f,z-1,d,n,1) && d[n]==13);
    }
    for(unsigned j=0;j<(full?6u:2u);j++) {
        assert(b4_pack(x,n,exact,z,p,team[j])==z && !memcmp(exact,f,z));
        assert(!b4_unpack(f,z,d,n,team[5-j]) && d[n]==13 && !memcmp(x,d,n));
        passed++;
    }
    printf("%s,%d,%zu,%016llx,%d\n",spec,p,z,(unsigned long long)indep_fnv(f,z),full?6:2);
    fflush(stdout);
    free(exact); free(shorter); free(x); free(f); free(d);
}
int main(int argc,char **argv) {
    (void)argv;
    assert(!b4_bound(B4_MAX+1));
    puts("input,policy,bytes,fnv,team_checks");
    const char *cases[]={"zero:0","zero:1","ramp:63","period:4096:9","random:4096:9",
        "binary:16384:14","text:16384:4","runs:8192:16","skew:8192:20","lzp:196608:19"};
    for(unsigned i=0;i<sizeof cases/sizeof *cases;i++)
        for(int p=0;p<=5;p++) check(cases[i],p,0);
    check("ramp:65535",4,0);
    check("smooth",5,0);
    check("text:131072:17",3,1);
    check("period:4194305:19",3,1);
    check("binary:1048577:14",0,1);
    if(argc>1) {
        check("zero:16777217",0,1);
        check("zero:134217728",3,1);
    }
    fprintf(stderr,"team round trips %u, short-capacity refusals %u, changed frames refused %u, mode mask %x\n",passed,caps,flips,modes);
    assert(modes==511);
}
