/* SPDX-License-Identifier: Apache-2.0
 * Probe the unmodified production functions, never a new format registration.
 * Link dead-section elimination so only the covered paths reach this binary. */
#include "kolmo.c"
/* Checks stay compiled under NDEBUG: they set QoS, write the input and the
 * table file. */
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"production.c/%d failed %s\n",__LINE__,#x); abort(); } } while(0)
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

static void report(const char *name,size_t n,size_t tn) {
    uint8_t payload[8]={T_TBL,',',0,3};
    put32(payload+4,(uint32_t)tn);
    size_t room=bwt18_bound(n+TBL_SLACK(n))+256*4+64;
    uint64_t enc=kmem_enc_codec(C_BWT,9,n);
    uint64_t stream=kmem_enc_codec(C_BWT,9,tn);
    uint64_t block=kmem_enc_block(C_BWT,9,n,room);
    uint64_t dec=blk_dec_need(C_BWT,4,n,payload,8,12,0);
    printf("%s,%zu,%zu,%llu,%llu,%llu,%llu,%llu,%llu\n",name,n,tn,
           (unsigned long long)enc,(unsigned long long)stream,
           (unsigned long long)(stream-enc),(unsigned long long)block,
           (unsigned long long)dec,(unsigned long long)kmem_declared(kmem_code(dec)));
}

int main(int argc,char **argv) {
#ifdef __APPLE__
    CHECK(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    CHECK(qos_class_self()==QOS_CLASS_BACKGROUND);
#endif
    CHECK(argc==2);
    const size_t rows=32768, n=rows*11;
    uint8_t *raw=malloc(n+1),*t=malloc(n+TBL_SLACK(n)+64),*r=malloc(n+64);
    CHECK(raw && t && r);
    for(size_t i=0;i<rows;i++)
        CHECK(snprintf((char *)raw+11*i,12,"%u,%u,%u,%u\n",(unsigned)(i%10),
            10+(unsigned)(i%90),10+(unsigned)(i*7%90),10+(unsigned)(i*13%90))==11);
    unsigned modes=0;
    int64_t tn=tbl2_encode(raw,n,',',4,0,NULL,t,&modes);
    fprintf(stderr,"table bytes %zu -> %lld\n",n,(long long)tn);
    CHECK(tn>(int64_t)(n+TSLACK) && (size_t)tn<=n+TBL_SLACK(n)-64);
    CHECK(!tbl2_decode(t,tn,',',r,n) && !memcmp(r,raw,n));
    FILE *out=fopen(argv[1],"wb");
    CHECK(out && fwrite(t,1,(size_t)tn,out)==(size_t)tn && !fclose(out));
    puts("case,raw,stream,encode_raw,encode_stream,difference,block_hypothesis,decode,declared");
    report("table_roundtrip",n,(size_t)tn);
    for(size_t m=32u<<20; m<=(128u<<20); m*=2) {
        report("format_limit",m,m+TBL_SLACK(m));
        report("writer_limit",m,m+TBL_SLACK(m)-64);
    }
    free(raw);free(t);free(r);zs_trim();
}
