/* SPDX-License-Identifier: Apache-2.0
 * Standalone gated development build. One caller, synchronous entry only.
 * The gate and archive construction are common to the two experimental routers.
 * No pathname, fitted dictionary, label, size oracle or second root encoder. */
typedef unsigned char byte4i;
#define DECL4(k) size_t k##_enc(const byte4i*,size_t,byte4i*,size_t); \
                 int k##_dec(const byte4i*,size_t,byte4i*,size_t)
DECL4(h4b); DECL4(h4e); DECL4(i4c);
#ifdef I4_LOG
#define NOTE4(c,n,z,cap,l) i4_log(c,n,z,cap,l)
#else
#define NOTE4(c,n,z,cap,l) ((void)0)
#endif
/* A two-scale check. Require a mostly affine lag both globally and in
 * every quarter. Credit gain over adjacent equality. Bounded distance. */
int i4_pick(const byte4i *x,size_t n) {
    if(n<1024 || n>(2u<<20))return 0;
    unsigned text=0, adjacent=0;
    for(unsigned j=0;j<256;j++){
        size_t i=64+(n-96)*j/256+(j*13%32);
        text+=x[i]>=32 && x[i]<127;
        adjacent+=x[i]==x[i-1];
    }
    if(text>216)return 0;
    for(unsigned k=2;k<=32;k++){
        unsigned total=0,low=64;
        for(unsigned q=0;q<4;q++){
            unsigned score=0;
            for(unsigned t=0;t<64;t++){
                unsigned j=q*64+t;
                size_t i=64+(n-96)*j/256+(j*13%32);
                score+=(byte4i)(x[i]-2*x[i-k]+x[i-2*k])==0;
            }
            total+=score;
            if(low>score) low=score;
        }
        if(low>=44 && total>=212 && total>adjacent+96)return 'C';
    }
    if(n<4096 || adjacent>80)return 0;
    /* Bounded same-offset echo witness. Exclude short runs. */
    uint32_t at[2048]={0};
    for(unsigned j=0;j<1024;j++){
        size_t i=(n/2-32)*j/1024;
        at[(get32(x+i)*UINT32_C(2654435761))>>21]=(uint32_t)i+1;
    }
    size_t prev=0;
    unsigned hits=0;
    for(size_t i=n/2;i+32<=n && i<n/2+16384;i++){
        unsigned p=at[(get32(x+i)*UINT32_C(2654435761))>>21];
        if(p && !memcmp(x+i,x+p-1,32)){
            size_t gap=i+1-p;
            hits=prev==gap ? hits+1 : 1;
            if(hits==3)return 'E';
            prev=gap; i+=31;
        }
    }
    return 0;
}
#ifdef I4_PRIVATE
/* This build cannot encode nested bzip2. Do not attempt rebuilds. */
int32_t kolmo_sais_bwt_aux(const uint8_t*t,uint8_t*u,int32_t*a,int32_t n,int32_t r,int32_t*i,int32_t nt){
    (void)t;(void)u;(void)a;(void)n;(void)r;(void)i;(void)nt;
    return -1;
}
static size_t i4_private(int arm,const byte4i *p,size_t n,byte4i *out,size_t cap){
    if(n<3 || n>(2u<<20) || cap<2)return 0;
    size_t z=0;
    if(arm=='B')z=h4b_enc(p,n,out+1,cap-1);
    if(arm=='C')z=i4c_enc(p,n,out+1,cap-1);
    if(arm=='E')z=h4e_enc(p,n,out+1,cap-1);
    if(!z || z>=cap || z+1>=n)return 0;
    *out=(byte4i)arm;
    return z+1;
}
static size_t i4_top(codec_ctx*x,int c,int l,const byte4i*p,size_t n,byte4i*out,size_t cap){
    if(c!=C_BWT)return codec_compress(x,c,l,p,n,out,cap);
    size_t z=i4_private('B',p,n,out,cap);
    NOTE4('B',n,z,cap,l);
    return z;
}
static int i4_read(codec_ctx*x,int c,const byte4i*p,size_t z,byte4i*out,size_t n){
    if(c!=C_BWT)return codec_decompress(x,c,p,z,out,n);
    if(z<2 || z>=n || n>(2u<<20))return -1;
    if(*p=='B')return h4b_dec(p+1,z-1,out,n);
    if(*p=='C')return i4c_dec(p+1,z-1,out,n);
    if(*p=='E')return h4e_dec(p+1,z-1,out,n);
    return -1;
}
#endif
/* Policy 0 = fixed planner. 1 = automatic. Letters are diagnostics only.
 * A forced root gets the entire single-block framing cost and stored fallback. */
int64_t i4_system(const byte4i*p,size_t n,byte4i*out,size_t cap,const kolmo_params*params,int level,int policy){
    if(n>(2u<<20) || params->mem_limit!=((uint64_t)1<<30))return -1;
#ifdef KOLMO_T_REBUILD
    if(params->transforms & KOLMO_T_REBUILD)return -1;
#endif
    int arm=level==9 && policy==1 ? i4_pick(p,n) : policy>1 ? policy : 0;
    if(!arm)return kolmo_compress(p,n,out,cap,params);
    if(cap<n+52 || n<2)return -1;
    memset(out,0,52);
#ifdef I4_PRIVATE
    memcpy(out,"KI41",4);
    size_t z=i4_private(arm,p,n,out+52,cap-52);
    NOTE4(arm,n,z,cap-52,level);
#else
    memcpy(out,"CZN1",4);
    const kolmo_bwt_params def=KOLMO_BWT_DEFAULTS;
    int rc=kolmo_bwt_compress(p,out+52,cap-52,(int)n,&def,params->threads);
    size_t z=rc>0 && (size_t)rc<n ? (size_t)rc:0;
    NOTE4(C_BWT,n,z,cap-52,level);
#endif
    out[4]=KOLMO_MAX_VERSION; out[5]=(uint8_t)params->mode;
    out[11]=kmem_code(64u<<20);
    put64(out+12,n); put32(out+20,1); put32(out+24,(uint32_t)n);
    put32(out+32,(uint32_t)n);
    out[44]=z?C_BWT:C_STORE;
    if(!z){memcpy(out+52,p,n);z=n;}
    put32(out+36,(uint32_t)z+4);
    put32(out+40,blk_sum(p,n));
    put32(out+28,kolmo_crc32c(kolmo_crc32c(0,out,28),out+32,16));
    return (int64_t)z+52;
}
