/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane U): new file, a check, not codec code. The decoder's heap against its bound with lane U's
 * changes: b4_unpack() and b4_unpack_ex() with the input release, both against b4_decode_heap(),
 * for policies 7-12 at 1-4 threads, on generated inputs and the files given; every decode
 * exact. The codec's own malloc/calloc/free are counted as in heap_check.c (included: phase4j's sort.c, inverse.c,
 * frame.c and model/pjm.c with the counting allocator). The frame copy that the release frees is the test's own
 * memory (the real malloc), as the command-line shell's mapping is: it is not part of the codec's heap.
 * It also checks that the release is real: release() frees the frame copy, so under ASan any read of the frame after
 * the release is a use-after-free report.
 *   heap_u [FILE...]     (build: probes-u/build.sh heap; normal scale and -DP4J_TEST_SCALE) */
#include "../heap_check.c"
#undef malloc
#undef calloc
#undef free
#include <stdio.h>
static void rel_free(void *ctx) { uint8_t **p=ctx; free(*p); *p=NULL; }
static uint64_t st=0x1234567887654321ull;
static uint32_t rn(void) { st^=st<<13; st^=st>>7; st^=st<<17; return (uint32_t)st; }
static int one(const char *name,const uint8_t *x,size_t n) {
    int bad=0;
    for(int policy=7;policy<=12;policy++) {
        size_t cap=b4_bound(n);
        uint8_t *fr=malloc(cap),*back=malloc(n?n:1);
        size_t z=b4_pack(x,n,fr,cap,policy,1);
        if(!z && n>(size_t)B4_MAX) { printf("%s: above B4_MAX at this scale, skipped\n",name); free(fr); free(back); return 0; }
        if(!z) { printf("%s policy %d: pack failed\n",name,policy); return 1; }
        for(int t=1;t<=4;t++)
            for(int rel=0;rel<2;rel++) {
                size_t bound=b4_decode_heap(fr,z,n,t);
                uint8_t *copy=malloc(z);
                memcpy(copy,fr,z);
                memset(back,0,n);
                size_t base=atomic_load(&live);
                atomic_store(&peak,base);
                int rc=rel?b4_unpack_ex(copy,z,back,n,t,SIZE_MAX,rel_free,&copy):b4_unpack(copy,z,back,n,t);
                size_t used=atomic_load(&peak)-base;
                int ok=!rc && !memcmp(back,x,n) && used<=bound && atomic_load(&live)==base && (!rel || !copy);
                printf("heap_u %s n=%zu policy %d threads %d release %d: peak %zu bound %zu slack %lld %s\n",name,n,
                       policy,t,rel,used,bound,(long long)bound-(long long)used,ok?"ok":"FAIL");
                bad|=!ok;
                free(copy);
            }
        free(fr); free(back);
    }
    return bad;
}
int main(int argc,char **argv) {
    int bad=0;
    /* generated: word text and a 'runs' column, at sizes around the walk's 2 MiB (normal scale) */
#ifdef P4J_TEST_SCALE
    size_t sizes[]={5000,70000,300000,1000000};
#else
    size_t sizes[]={(1<<21)-1,(1<<21)+1,3000000,9000000};
#endif
    static const char *w[]={"the ","of ","and ","to ","in ","a ","is ","that ","for ","it ","as ","was ","with ","be "};
    for(size_t s=0;s<sizeof sizes/sizeof *sizes;s++) {
        size_t n=sizes[s];
        uint8_t *x=malloc(n);
        for(size_t i=0;i<n;) { const char *p=w[rn()%14]; while(*p && i<n) x[i++]=(uint8_t)*p++; }
        char name[64];
        snprintf(name,sizeof name,"words%zu",n);
        bad|=one(name,x,n);
        for(size_t i=0;i<n;) { size_t r=1+rn()%40; uint8_t c=(uint8_t)(rn()%5); while(r-- && i<n) x[i++]=c; }
        snprintf(name,sizeof name,"runs%zu",n);
        bad|=one(name,x,n);
        free(x);
    }
    for(int a=1;a<argc;a++) {
        FILE *f=fopen(argv[a],"rb");
        if(!f) { perror(argv[a]); return 2; }
        fseek(f,0,SEEK_END);
        size_t n=(size_t)ftell(f);
        fseek(f,0,SEEK_SET);
        uint8_t *x=malloc(n?n:1);
        if(fread(x,1,n,f)!=n) return 2;
        fclose(f);
        bad|=one(argv[a],x,n);
        free(x);
    }
    printf("heap_u: %s\n",bad?"FAIL":"every decode exact and within its bound (b4_unpack and b4_unpack_ex, policies 7-12, threads 1-4)");
    return bad;
}
