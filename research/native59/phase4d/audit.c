/* SPDX-License-Identifier: Apache-2.0
 * Untimed, same-process comparisons of two P4B1 frame implementations.
 * Tests and the verification oracle are not charged to the codec. */
#include "probe.h"
#include "indep.h"
#include "rounding.h"
#define D4_ROUND 1
#include "admission.h"
#ifdef NDEBUG
#error "The admission audit requires assertions"
#endif
#include <assert.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

size_t old_encode_heap(const uint8_t *,size_t,int,int);
size_t old_decode_heap(const uint8_t *,size_t,size_t,int);
size_t old_pack(const uint8_t *,size_t,uint8_t *,size_t,int,int);
int old_unpack(const uint8_t *,size_t,uint8_t *,size_t,int);

static unsigned rows,mode_mask,short_enc,short_dec,faults;
static size_t max_frame;

static void unchanged(const uint8_t *p,size_t n) {
    for(size_t i=0;i<n;i++) assert(p[i]==0x37);
}
static uint8_t *input(const char *spec,int *n) {
    if(strcmp(spec,"smooth") && strcmp(spec,"smooth2")) return indep_make_input(spec,n);
    *n=!strcmp(spec,"smooth")?32768:2*(1<<22)+791;
    uint8_t *x=malloc(*n);
    assert(x);
    uint64_t seed=31415;
    for(int i=0;i<*n;i++) x[i]=(uint8_t)(20+(i>>6)%200+indep_splitmix(&seed)%17);
    return x;
}
static void run_case(const char *spec,int p,int t,size_t expected,uint64_t hash) {
    int len;
    uint8_t *x=input(spec,&len);
    assert(x && len>=0);
    size_t n=(size_t)len,cap=b4_bound(n);
    uint8_t *f=malloc(cap),*raw=malloc(n+1);
    assert(f && raw);
    if(n>max_frame) max_frame=n;

    size_t oe=old_encode_heap(x,n,p,t),e=b4_encode_heap(x,n,p,t);
    assert(e<=oe && oe!=SIZE_MAX);
    begin_trace(0,0);
    size_t z=old_pack(x,n,f,cap,p,t);
    Usage oe_used=end_trace(oe);
    assert(z && z<=cap);
    if(expected) assert(z==expected && indep_fnv(f,z)==hash);
    size_t od=old_decode_heap(f,z,n,t),d=b4_decode_heap(f,z,n,t);
    assert(d<=od && od!=SIZE_MAX);
    raw[n]=0x37;
    begin_trace(0,0);
    assert(!old_unpack(f,z,raw,n,t) && raw[n]==0x37 && !memcmp(x,raw,n));
    Usage od_used=end_trace(od);
    memset(raw,0x37,n+1);
    uint8_t *exact=malloc(z+1);
    assert(exact);
    memset(exact,0x37,z+1);

    /* Reject before any worker or allocation, and leave output intact. */
    begin_trace(0,0);
    if(e) { assert(!b4_pack_limited(x,n,exact,z,p,t,e-1)); short_enc++; }
    if(d) { assert(b4_unpack_limited(f,z,raw,n,t,d-1)); short_dec++; }
    assert(!end_trace(0).calls);
    unchanged(exact,z+1);
    unchanged(raw,n+1);

    begin_trace(0,0);
    assert(!b4_pack_limited(x,n,exact,z-1,p,t,e) && exact[z-1]==0x37);
    end_trace(e);
    begin_trace(0,0);
    assert(b4_pack_limited(x,n,exact,z,p,t,e)==z && !memcmp(f,exact,z) && exact[z]==0x37);
    Usage exact_used=end_trace(e);
    begin_trace(0,0);
    assert(!b4_unpack_limited(exact,z,raw,n,t,d) && !memcmp(x,raw,n) && raw[n]==0x37);
    Usage dec_used=end_trace(d);

    /* Oversized and, for a large two-block case, just enough space
     * for the first raw slot but not the second until compaction. */
    uint8_t *wide=malloc(cap+24);
    assert(wide);
    wide[cap+23]=0x37;
    begin_trace(0,0);
    assert(b4_pack_limited(x,n,wide,cap+23,p,t,e)==z && !memcmp(f,wide,z) && wide[cap+23]==0x37);
    Usage wide_used=end_trace(e);
    if(!strcmp(spec,"binary:1118576:14")) {
        size_t partial=(1<<20)+1100;
        assert(z<partial && partial<cap);
        wide[partial]=0x37;
        begin_trace(0,0);
        assert(b4_pack_limited(x,n,wide,partial,p,t,e)==z && !memcmp(f,wide,z) && wide[partial]==0x37);
        end_trace(e);
    }
    free(wide);

    /* Inject allocation refusal at every position for smaller examples. */
    if(n<=65535) {
        for(size_t i=1;i<=exact_used.calls;i++) {
            begin_trace(i,0);
            assert(!b4_pack_limited(x,n,exact,z,p,t,e));
            end_trace(e);
            faults++;
        }
        for(size_t i=1;i<=dec_used.calls;i++) {
            begin_trace(i,0);
            assert(b4_unpack_limited(f,z,raw,n,t,d));
            end_trace(d);
            faults++;
        }
    }
    char methods[129]={0};
    size_t block=p==B4_SMALL?1u<<20:1u<<22;
    for(size_t at=0,i=0;at<n;at+=block,i++) {
        unsigned mode=f[19+8*i];
        assert(mode<=MEAN);
        methods[i]="RBDKLCHGM"[mode];
        mode_mask|=1u<<mode;
    }
    printf("%s,%d,%d,%zu,%zu,%016" PRIx64 ",%s",spec,p,t,n,z,indep_fnv(f,z),methods);
    printf(",%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu",oe,oe_used.peak,oe_used.calls,e,
           wide_used.peak,wide_used.calls,exact_used.peak,exact_used.calls);
    printf(",%zu,%zu,%zu,%zu,%zu,%zu\n",od,od_used.peak,od_used.calls,d,dec_used.peak,dec_used.calls);
    free(exact); free(raw); free(f); free(x);
    rows++;
    fflush(stdout);
}

typedef struct { D4Call call; uint8_t *out; size_t heap,z; } Work;
static void *invoke(void *arg) {
    Work *w=arg;
    D4Call c=w->call;
    if(c.mode==D4_PACK)
        assert(b4_pack_limited(c.src,c.n,w->out,c.bytes,c.policy,c.threads,w->heap)==w->z);
    else assert(!b4_unpack_limited(c.src,c.bytes,w->out,c.n,c.threads,w->heap));
    return NULL;
}
static void concurrent(void) {
    /* Disjoint caller buffers, two simultaneous single-worker operations.
     * The verification inputs are additional harness storage. */
    const char *cases[]={"text:131072:17","binary:262145:44"};
    int policies[]={B4_COPY,B4_SMALL};
    uint8_t *x[2],*f[2],*out[2];
    size_t n[2],z[2],cap[2];
    for(int i=0;i<2;i++) {
        int len;
        x[i]=input(cases[i],&len);
        assert(x[i]);
        n[i]=(size_t)len;
        cap[i]=b4_bound(n[i]);
        f[i]=malloc(cap[i]);
        out[i]=malloc(cap[i]);
        assert(f[i] && out[i]);
        z[i]=old_pack(x[i],n[i],f[i],cap[i],policies[i],1);
        assert(z[i]);
    }
    D4Plan enc={0},dec_plan={0};
    puts("pair,charged_io,heap_bound,heap_peak,extra,required,round_code,rounded_bytes");
    for(int test=0;test<4;test++) {
        Work w[2];
        D4Call calls[2];
        uint64_t io=0,extra=98765;
        for(int i=0;i<2;i++) {
            int dec=(test>>i)&1;
            size_t bytes=dec?z[i]:cap[i];
            calls[i]=(D4Call){dec?D4_UNPACK:D4_PACK,dec?f[i]:x[i],n[i],bytes,policies[i],1};
            size_t heap=dec?b4_decode_heap(f[i],z[i],n[i],1):b4_encode_heap(x[i],n[i],policies[i],1);
            assert(heap && heap!=SIZE_MAX);
            w[i]=(Work){calls[i],out[i],heap,z[i]};
            io+=((n[i]+7)/8+(bytes+7)/8)*8;
            /* Existing allocations are larger than logical lengths. */
            extra+=dec?(cap[i]-z[i]+cap[i]-n[i]):0;
        }
        D4Plan p;
        assert(!d4_admit(calls,2,extra,UINT64_MAX,&p));
        assert(p.io==io && p.heap==w[0].heap+w[1].heap && p.required==extra+io+p.heap);
        assert(d4_admit(calls,2,extra,p.required-1,&p)==1);
        assert(d4_admit(calls,2,extra,0,&p)==1);
        assert(!d4_admit(calls,2,extra,p.required,&p));
        uint8_t code=kmem_code(p.required);
        uint64_t rounded=kmem_declared(code);
        assert(rounded>=p.required && code && kmem_declared((uint8_t)(code-1))<p.required);

        if(test==0) enc=p;
        if(test==3) dec_plan=p;
        begin_trace(0,1);
        pthread_t child;
        assert(!pthread_create(&child,NULL,invoke,w));
        invoke(w+1);
        assert(!pthread_join(child,NULL));
        Usage used=end_trace(p.heap);
        for(int i=0;i<2;i++) {
            int dec=calls[i].mode==D4_UNPACK;
            assert(!memcmp(out[i],dec?x[i]:f[i],dec?n[i]:z[i]));
        }
        printf("%c%c,%" PRIu64 ",%" PRIu64 ",%zu,%" PRIu64 ",%" PRIu64 ",%u,%" PRIu64 "\n",
               test&1?'D':'E',test&2?'D':'E',io,p.heap,used.peak,extra,p.required,code,rounded);
        assert(d4_admit(calls,2,UINT64_MAX,UINT64_MAX,&p)<0);
        assert(d4_admit(calls,0,0,UINT64_MAX,&p)<0);
        assert(d4_admit(NULL,1,0,UINT64_MAX,&p)<0);
        assert(d4_admit(calls,2,0,UINT64_MAX,NULL)<0);
        calls[0].threads=17;
        assert(d4_admit(calls,2,0,UINT64_MAX,&p)<0);
        calls[0].threads=1;
        calls[0].mode=D4_PACK; calls[0].src=x[0]; calls[0].bytes=SIZE_MAX;
        if(sizeof(size_t)==8) assert(d4_admit(calls,2,0,UINT64_MAX,&p)<0);
    }
    D4Envelope envelope;
    assert(!d4_round(&enc,&dec_plan,UINT64_MAX,&envelope));
    assert(envelope.required==enc.required && envelope.declared>=dec_plan.required);
    assert(d4_round(&enc,&dec_plan,envelope.required-1,&envelope)==1);
    assert(!d4_round(&enc,&dec_plan,envelope.required,&envelope));
    /* Simulated fixed decode overhead puts the exact declaration above
     * encode. The unrounded decode plan must then be declined. */
    dec_plan.required=enc.required+1;
    assert(d4_round(&enc,&dec_plan,dec_plan.required,&envelope)==1);
    assert(envelope.required==envelope.declared && envelope.declared>dec_plan.required);
    assert(!d4_round(&enc,&dec_plan,envelope.required,&envelope));
    dec_plan.required=kmem_declared(255)+1;
    assert(d4_round(&enc,&dec_plan,UINT64_MAX,&envelope)<0);
    for(int i=0;i<2;i++) { free(x[i]); free(f[i]); free(out[i]); }
}
int main(int argc,char **argv) {
#ifdef __APPLE__
    /* A sandbox may deny process-wide nice. Also request background QoS. */
    if(pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0))
        fputs("warning: background QoS request unavailable\n",stderr);
#endif
    if(argc==2 && !strcmp(argv[1],"pairs")) { concurrent(); return 0; }
    puts("input,policy,threads,raw,stored,fnv,modes,old_e_bound,old_e_peak,old_e_allocs,new_e_bound,new_wide_peak,new_wide_allocs,new_exact_peak,new_exact_allocs,old_d_bound,old_d_peak,old_d_allocs,new_d_bound,new_d_peak,new_d_allocs");
    FILE *in=fopen("../phase4b/evidence/final-threads.csv","r");
    char line[200],spec[64];
    assert(in && fgets(line,sizeof line,in));
    int large=argc==2 && !strcmp(argv[1],"large");
    while(fgets(line,sizeof line,in)) {
        int p;
        size_t expected;
        uint64_t hash;
        assert(sscanf(line,"%63[^,],%d,%zu,%" SCNx64,spec,&p,&expected,&hash)==4);
        if(!strcmp(spec,"zero:16777217")) continue;
        if((strcmp(spec,"zero:134217728")==0)!=large) continue;
        run_case(spec,p,2,expected,hash);
    }
    assert(!ferror(in) && !fclose(in));
    if(!large) {
        assert(rows==65 && mode_mask==511);
        run_case("binary:1118576:14",B4_SMALL,2,0,0);
        run_case("period:8388611:19",B4_COPY,2,0,0);
        run_case("smooth2",B4_PREDICT,2,0,0);
        run_case("smooth2",B4_PREDICT,1,0,0);
    } else assert(rows==1 && max_frame==B4_MAX);
    fprintf(stderr,"rows %u, modes 0x%x, short encode/decode budgets %u/%u, injected failures %u\n",
            rows,mode_mask,short_enc,short_dec,faults);
}
