/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17: new file, not Codex code (lane B). Heap-bound check for policy B4_TRIAL. A B4_TRIAL block
 * decides its mode inside the encode job (trial(), exact_trial(), copy_pays()), so b4_encode_heap() must cover
 * every path a job can take. This program counts exactly the codec's own requests (heap_check.c: phase4j's
 * frame.c, sort.c and inverse.c with counting malloc/calloc/free; KRANS is compiled separately, as in Codex's
 * probe) and asserts, for every input and thread team 1, 2 and 4, that the peak stays within b4_encode_heap()
 * and that b4_pack_limited() refuses one byte less. Inputs: generated kinds at sizes on both sides of every
 * threshold of the trial (64, 1024, TRIAL_EXACT = 128 KiB, the prefix stop at 256 KiB, COPY_TRIAL_MAX = 1 MiB,
 * the 4 MiB block), plus any files named on the command line (build.sh target "heap" passes the panel).
 *   trial_heap [FILE...]      prints one line per input: name n frame_bytes peak bound; exit 0 = all within
 * CLAUDE 2026-12-17 (lane C): also policy B4_P4J (encode and decode bounds), see one(). */
#include "heap_check.c"
#include <stdio.h>

static uint64_t state=UINT64_C(20261217);
static uint64_t rnd(void) { /* splitmix64 */
    uint64_t z=(state+=UINT64_C(0x9E3779B97F4A7C15));
    z=(z^(z>>30))*UINT64_C(0xBF58476D1CE4E5B9);
    z=(z^(z>>27))*UINT64_C(0x94D049BB133111EB);
    return z^(z>>31);
}
static void gen(uint8_t *x,size_t n,int kind) {
    uint64_t v=rnd();
    for(size_t i=0;i<n;i++) switch(kind) {
        case 0: x[i]=(uint8_t)rnd(); break;                                  /* incompressible: flat */
        case 1: x[i]=(uint8_t)(i%4==0?(v+=rnd()%64-32):v>>(8*(i%4))); break; /* 4-byte lanes: DIFFERENCE */
        case 2: x[i]=(uint8_t)(v+=rnd()%7-3); break;                         /* byte walk: DELTA/MEAN */
        case 3: x[i]=(uint8_t)(rnd()%5==0?rnd():' '+i%37); break;            /* text-like, periodic */
        default: /* random stretches with long copies of earlier ones: the copy prefilter passes */
            if(i>=4096 && rnd()%64==0) {
                size_t from=rnd()%(i-2048),len=256+rnd()%4096;
                for(size_t j=0;j<len && i<n;j++,i++) x[i]=x[from+j];
                i--;
            } else x[i]=(uint8_t)(rnd()%(rnd()%2?256:16));
    }
}
/* CLAUDE 2026-12-17 (lane C): every input is checked under B4_TRIAL (lane B) and B4_P4J (the P4J1 frame, coded
 * in place in the output buffer, so its bound has no staging buffer); for B4_P4J the decoder's peak is also
 * checked against b4_decode_heap() at 1, 2 and 4 threads (the inverse may get several threads and, in wide mode,
 * copies the column). */
static int one(const char *name,const uint8_t *x,size_t n) {
    /* CLAUDE 2026-12-17 (lane E): and the five PJM policies (P4J2), encode and decode bounds as B4_P4J */
    static const int team[]={1,2,4},policies[]={B4_TRIAL,B4_P4J,B4_PJM_LITE,B4_PJM_MIX,B4_PJM_FAST,B4_PJM_STRONG,B4_PJM_AUTO};
    size_t cap=b4_bound(n);
    uint8_t *f=malloc(cap?cap:1); /* counted, but allocated before begin_probe(), so not in the peak */
    uint8_t *back=malloc(n?n:1);
    int bad=0;
    for(int q=0;q<7 && !bad;q++) { /* CLAUDE 2026-12-17 (lane E): was q<2 */
        int policy=policies[q];
        for(int t=0;t<3;t++) {
            size_t bound=b4_encode_heap(x,n,policy,team[t]);
            begin_probe();
            size_t z=b4_pack(x,n,f,cap,policy,team[t]);
            size_t used=atomic_load(&peak)-initial;
            if(!z || live!=initial || used>bound) bad=1;
            if(bound && b4_pack_limited(x,n,f,cap,policy,team[t],bound-1)) bad=1;
            size_t dused=0,dbound=0;
            if(!bad && policy>=B4_P4J) { /* CLAUDE 2026-12-17 (lane E): was policy==B4_P4J */
                dbound=b4_decode_heap(f,z,n,team[t]);
                begin_probe();
                int rc=b4_unpack(f,z,back,n,team[t]);
                dused=atomic_load(&peak)-initial;
                if(rc || live!=initial || dused>dbound || memcmp(back,x,n)) bad=1;
            }
            if(t==0 || bad) printf("%s policy=%d n=%zu threads=%d frame=%zu peak=%zu bound=%zu dec_peak=%zu dec_bound=%zu %s\n",
                                   name,policy,n,team[t],z,used,bound,dused,dbound,bad?"FAIL":"ok");
            if(bad) break;
        }
    }
    free(f); free(back);
    return bad;
}
/* CLAUDE 2026-12-23 (lane SF): FRAMES OF SEVERAL BLOCKS DECODED ON 2+ THREADS (lanes/S-verify-review.md and
 * S-verify-equiv.md, finding 1: b4_decode_heap() was below the measured peak there, because a block's inverse got
 * the block's share of one thread while another block was still in phase 1, and on one thread the inverse takes the
 * multi-start walk, whose pool the bound did not count). A word text of TWO_N bytes (two blocks; normal build: 70
 * MiB, two blocks of 35 MiB, columns far above the walk's 2 MiB; P4J_TEST_SCALE build: 1 MB, four blocks of 256 KB,
 * above its 4 KiB), every P4J policy (7-12), packed once at four threads (the bytes do not depend on it), decoded at
 * 1, 2, 3 and 4 threads: peak <= b4_decode_heap() and the same bytes. */
#ifdef P4J_TEST_SCALE
enum { TWO_N=1000000 };
#else
enum { TWO_N=70<<20 };
#endif
/* CLAUDE 2026-12-24 (lane T): two_blocks() now takes the size and also checks the ENCODER: every policy packed at 1, 2
 * and 4 threads, peak <= b4_encode_heap(), one byte less refused, and the frame identical at every count (lane T's
 * T3 codes lite's blocks one after another with every thread, so its bound changed form: one worker, inner =
 * threads). Called with TWO_N (two blocks above 64 MiB) and TWO_L (lite's new split, 32-64 MiB; lane T's T1).
 * Was: decode only, TWO_N only, packed at four threads. */
#ifdef P4J_TEST_SCALE
enum { TWO_L=400000 };
#else
enum { TWO_L=48<<20 };
#endif
/* CLAUDE 2026-12-25 (lane R7C): two_blocks_p(): policies first..last (two_blocks(): all, 7-12, as before), so that the
 * guard's check (TRIAL_HEAP_TWO=lite, below) runs lite alone */
static int two_blocks_p(size_t n,int first,int last) {
    static const char *w[]={"the ","of ","and ","a ","to ","in ","is ","you ","that ","it ","he ","was ","for ","on ",
                            "are ","as ","with ","his ","they ","I ","at ","be ","this ","have ","from ","or ","one ",
                            "had ","by ","word ","but ","not "};
    size_t cap=b4_bound(n); /* CLAUDE 2026-12-24 (lane T): n is the argument; was TWO_N */
    uint8_t *x=malloc(n),*f=malloc(cap),*back=malloc(n),*ref=malloc(cap); /* ref: lane T, the frame at one thread */
    int bad=0;
    if(!x || !f || !back || !ref) return 1;
    for(size_t i=0;i<n;) {
        const char *s=w[rnd()%32];
        for(;*s && i<n;s++) x[i++]=(uint8_t)*s;
        if(!(rnd()&15) && i<n) x[i++]=(uint8_t)(rnd()%10==0?'\n':'0'+rnd()%10);
    }
    for(int policy=first;policy<=last && !bad;policy++) { /* CLAUDE 2026-12-25 (lane R7C): was B4_P4J..B4_PJM_AUTO */
        /* CLAUDE 2026-12-24 (lane T): the encoder at 1, 2 and 4 threads (see above); was one b4_pack() at 4 threads */
        static const int team[]={1,2,4};
        size_t z=0;
        for(int q=0;q<3;q++) {
            size_t bound=b4_encode_heap(x,n,policy,team[q]);
            begin_probe();
            size_t zt=b4_pack(x,n,f,cap,policy,team[q]);
            size_t used=atomic_load(&peak)-initial;
            int ok=zt && live==initial && used<=bound;
            if(ok && q==0) { z=zt; memcpy(ref,f,z); }
            else if(ok) ok=zt==z && !memcmp(f,ref,z);
            if(ok && bound && b4_pack_limited(x,n,f,cap,policy,team[q],bound-1)) ok=0;
            printf("two_blocks_enc policy=%d n=%zu threads=%d frame=%zu enc_peak=%zu enc_bound=%zu slack=%lld %s\n",
                   policy,n,team[q],zt,used,bound,(long long)bound-(long long)used,ok?"ok":"FAIL");
            if(!ok) { free(x); free(f); free(back); free(ref); return 1; }
        }
        memcpy(f,ref,z);
        for(int t=1;t<=4;t++) {
            size_t bound=b4_decode_heap(f,z,n,t);
            begin_probe();
            int rc=b4_unpack(f,z,back,n,t);
            size_t used=atomic_load(&peak)-initial;
            int ok=!rc && live==initial && used<=bound && !memcmp(back,x,n);
            printf("two_blocks policy=%d n=%zu blocks=%u threads=%d frame=%zu dec_peak=%zu dec_bound=%zu slack=%lld %s\n",
                   policy,n,(unsigned)((n+read32(f+8)-1)/read32(f+8)),t,z,used,bound,(long long)bound-(long long)used,
                   ok?"ok":"FAIL");
            if(!ok) bad=1;
        }
    }
    free(x); free(f); free(back); free(ref);
    return bad;
}
static int two_blocks(size_t n) { return two_blocks_p(n,B4_P4J,B4_PJM_AUTO); } /* CLAUDE 2026-12-25 (lane R7C) */
int main(int argc,char **argv) {
    static const size_t sizes[]={63,64,1023,1024,65536,131072,131073,262143,262144,700000,1048576,1048577,
                                 3000000,4194304,4194305,5000000};
    int bad=0;
    /* CLAUDE 2026-12-23 (lane SF): TRIAL_HEAP_TWO=only runs the two-block check alone (the test-scale twin) */
    const char *only=getenv("TRIAL_HEAP_TWO");
    /* CLAUDE 2026-12-25 (lane R7C): TRIAL_HEAP_TWO=lite: lite's 48 MiB input alone (TWO_L: lite's split guard runs, at
     * 1, 2 and 4 threads), with the count of the guard's mappings; build.sh heap's negative control (HP_G2_EXTRA) */
    if(only && !strcmp(only,"lite")) {
        bad=two_blocks_p(TWO_N,1,0); /* no policy: only draws TWO_N's input, so that TWO_L's is the default run's */
        bad|=two_blocks_p(TWO_L,B4_PJM_LITE,B4_PJM_LITE);
        printf("trial_heap: guard mappings counted: %lu\n",(unsigned long)atomic_load(&hp_gmaps));
        printf("trial_heap: %s\n",bad?"FAIL":"lite's two-block frame encoded within b4_encode_heap (threads 1, 2, 4; same frame) and decoded within b4_decode_heap (threads 1-4)");
        return bad;
    }
    if(only && !strcmp(only,"only")) {
        bad=two_blocks(TWO_N) | two_blocks(TWO_L); /* CLAUDE 2026-12-24 (lane T): sizes passed, TWO_L added */
        printf("trial_heap: %s\n",bad?"FAIL":"every two-block frame encoded within b4_encode_heap (threads 1, 2, 4; same frame) and decoded within b4_decode_heap (threads 1-4)");
        return bad;
    }
    bad|=two_blocks(TWO_N) | two_blocks(TWO_L); /* CLAUDE 2026-12-23 (lane SF); 2026-12-24 (lane T): sizes, TWO_L */
    uint8_t *x=malloc(5000000);
    for(unsigned s=0;s<sizeof sizes/sizeof *sizes;s++)
        for(int k=0;k<5;k++) {
            char name[32];
            snprintf(name,sizeof name,"kind%d",k);
            gen(x,sizes[s],k);
            bad|=one(name,x,sizes[s]);
        }
    free(x);
    for(int a=1;a<argc;a++) {
        FILE *fp=fopen(argv[a],"rb");
        if(!fp) { perror(argv[a]); return 2; }
        fseek(fp,0,SEEK_END); long len=ftell(fp); fseek(fp,0,SEEK_SET);
        if(len>B4_MAX) { fclose(fp); continue; } /* one frame holds at most B4_MAX bytes */
        uint8_t *y=malloc(len?(size_t)len:1);
        if(fread(y,1,(size_t)len,fp)!=(size_t)len) return 2;
        fclose(fp);
        const char *base=strrchr(argv[a],'/');
        bad|=one(base?base+1:argv[a],y,(size_t)len);
        free(y);
    }
    printf("trial_heap: guard mappings counted: %lu\n",(unsigned long)atomic_load(&hp_gmaps)); /* CLAUDE 2026-12-25 (lane R7C) */
    printf("trial_heap: %s\n",bad?"FAIL":"every B4_TRIAL, B4_P4J and PJM-policy frame within b4_encode_heap (threads 1, 2, "
           "4), one byte less refused; every B4_P4J and PJM-policy frame decoded within b4_decode_heap");
    return bad;
}
