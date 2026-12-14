/* SPDX-License-Identifier: Apache-2.0
 * Parallel entropy stripes use the sort/LF scratch before it is reused.
 * Each worker owns one aligned model and one output slot in a batch. */
typedef struct {
    const uint8_t *src;
    uint8_t *dst;
    size_t n, size;
    int rc;
} Part;

typedef struct {
    Part part[16];
    uint8_t *base;
    size_t stride, capacity;
    unsigned coder;
    int encode, count;
} Batch;

static void run_batch(void *opaque,int id,int threads,kolmo_team *team) {
    Batch *b=opaque;
    (void)team;
    /* A partial or unavailable crew may give us fewer workers than requested. */
    for(int i=id;i<b->count;i+=threads) {
        Part *p=&b->part[i];
        void *model=b->base+(size_t)i*b->stride;
        if(b->encode) {
            p->rc=p3_model_encode(p->src,p->n,p->dst,b->capacity,&p->size,
                                  model,p3_model_bytes(),b->coder);
        } else {
            p->rc=p3_model_decode(p->src,p->size,p->dst,p->n,
                                  model,p3_model_bytes(),b->coder);
        }
    }
}

/* Return 1 to retry the original serial path, -1 for malformed input or
 * output capacity failure. Never encode a different frame to fit scratch. */
static int parts(kolmo_crew *crew,int workers,int encode,const uint8_t *src,
                 size_t len,uint8_t *dst,size_t m,size_t *written,
                 void *work,size_t bytes,unsigned coder,unsigned shift) {
    if(!crew || workers<2 || !shift || coder>1) return 1;
    size_t chunk=(size_t)1<<shift;
    size_t model=(p3_model_bytes()+7)&~(size_t)7;
    Batch b={.base=work,.capacity=encode?2*chunk+64:0,.coder=coder,.encode=encode};
    b.stride=model+b.capacity;
    int lanes=workers>16?16:workers;
    if((size_t)lanes>bytes/b.stride) lanes=(int)(bytes/b.stride);
    if(lanes<2) return 1;
    size_t used=0,off=0;
    while(off<m) {
        b.count=0;
        while(b.count<lanes && off<m) {
            Part *p=&b.part[b.count];
            p->n=m-off<chunk?m-off:chunk;
            if(encode) {
                p->src=src+off;
                p->dst=b.base+b.stride*(size_t)b.count+model;
            } else {
                if(len-used<4) return -1;
                p->size=get32(src+used);
                used+=4;
                if(!p->size || p->size>len-used) return -1;
                p->src=src+used; p->dst=dst+off;
                used+=p->size;
            }
            off+=p->n;
            b.count++;
        }
        kolmo_crew_run(crew,b.count,run_batch,&b);
        for(int j=0;j<b.count;j++) {
            Part *p=&b.part[j];
            if(p->rc) return encode?1:-1;
            if(encode) {
                if(!p->size || p->size>b.capacity) return -1;
                if(len-used<4 || p->size>len-used-4) return -1;
                put32(dst+used,p->size);
                memcpy(dst+used+4,p->dst,p->size);
                used+=4+p->size;
            }
        }
    }
    if(encode) *written=used;
    return encode || used==len?0:-1;
}
