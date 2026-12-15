/* SPDX-License-Identifier: Apache-2.0
 * Included only by the temporary private translation unit. */
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
extern int kolmo_pdfd_forward(const uint8_t *,size_t,const kolmo_pdfd_opts *,
                              uint8_t **,size_t *,kolmo_pdfd_stats *);
extern int kolmo_pdfd_inverse_into(const uint8_t *,size_t,uint8_t *,size_t,size_t *,
                                  const kolmo_pdfd_codecs *);
extern uint64_t kolmo_pdfd_scratch(const uint8_t *,size_t,const kolmo_pdfd_codecs *,int *);

static size_t reject(void *ctx,const uint8_t *bytes,size_t n) {
    (void)ctx; (void)bytes; (void)n;
    t.trial_keeps++;
    return 0;
}
int main(int argc,char **argv) {
#ifdef __APPLE__
    CHECK(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    CHECK(qos_class_self()==QOS_CLASS_BACKGROUND);
#endif
    CHECK(argc==8);
    FILE *f=fopen(argv[1],"rb");
    CHECK(f && !fseek(f,0,SEEK_END));
    long size=ftell(f);
    CHECK(size>=1 && size<=(8<<20) && !fseek(f,0,SEEK_SET));
    size_t n=(size_t)size,len=0;
    uint8_t *raw=malloc(n), *ref=NULL;
    CHECK(raw && fread(raw,1,n,f)==n && !fclose(f));
    kolmo_pdfd_opts op={0};
    op.min_comp=(uint32_t)strtoul(argv[3],NULL,10);
    op.kinds=(uint32_t)strtoul(argv[4],NULL,10);
    op.max_layout=strtoull(argv[5],NULL,10);
    op.max_inflate=(size_t)strtoull(argv[6],NULL,10);
    if (atoi(argv[7])) op.trial=reject;
    kolmo_pdfd_stats orig={0};
    CHECK(kolmo_pdfd_forward(raw,n,&op,&ref,&len,&orig)==0);
    CHECK(len>=6 && !memcmp(ref,"PDX1",4));
    uint64_t keep_calls=t.trial_keeps;
    telemetry baseline={0};
    for (enabled=0;enabled<=1;enabled++) {
        t=(telemetry){0};
        kolmo_pdfd_stats st={0};
        uint8_t *result=NULL;
        size_t z=0;
        CHECK(local_pdfd_forward(raw,n,&op,&result,&z,&st)==0);
        CHECK(z==len && !memcmp(result,ref,z) && !memcmp(&st,&orig,sizeof st));
        CHECK(t.calls+t.hits==t.requests && t.trial_keeps==keep_calls);
        if (!enabled) { baseline=t; ref_count=t.requests; }
        free(result);
    }
    CHECK(t.requests==baseline.requests && t.work==baseline.work && t.waste==baseline.waste);
    CHECK(t.layout==baseline.layout && t.limit==baseline.limit && t.trials<=baseline.trials);
    CHECK(t.compare_bound<=REPEAT_WAYS*n && t.compares>=t.hits);
    size_t got=0;
    uint8_t *out=malloc(n+1);
    CHECK(out && kolmo_pdfd_scratch(ref,len,NULL,NULL)>0);
    out[n]=0x5b;
    CHECK(!kolmo_pdfd_inverse_into(ref,len,out,n,&got,NULL));
    CHECK(got==n && out[n]==0x5b && !memcmp(out,raw,n));
    out[n-1]=0xa3;
    CHECK(kolmo_pdfd_inverse_into(ref,len,out,n-1,&got,NULL)!=0);
    CHECK(out[n-1]==0xa3 && out[n]==0x5b);
    FILE *save=fopen(argv[2],"wb");
    CHECK(save && fwrite(ref,1,len,save)==len && !fclose(save));
    uint64_t values[]={REPEAT_WAYS,n,len,orig.streams,orig.matched,orig.rebuilt,orig.reflated,orig.type1,
        baseline.calls,t.calls,t.hits,baseline.trials,t.trials,t.trial_keeps,baseline.work,t.work,
        t.limit,t.layout,t.waste,t.fills,t.evictions,t.compares,t.compares-t.hits,t.compare_bound,
        sizeof(repeat_cache),sizeof(repeat_slot),1};
    for(size_t j=0;j<sizeof values/sizeof values[0];j++) printf("%s%" PRIu64,j?",":"",values[j]);
    puts("");
    free(out); free(ref); free(raw);
    return 0;
}
