/* SPDX-License-Identifier: Apache-2.0
 * Frozen v1 payload-size comparison. No reference codec source is linked. */
#include "indep.h"
#include "trial.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NEED(cond) do { if (!(cond)) { fprintf(stderr,"Line %d: %s\n",__LINE__,#cond); exit(1); } } while (0)
enum { LIMIT = 262144 };
typedef struct {
    char spec[96];
    uint64_t hash;
    int n, rc[5];
    unsigned sets;
} sample;
typedef struct {
    int win, tie, loss, max, sum;
    char worst[96];
} stats;
static stats score[5];
static const char *names[]={"krange","rans","original","fused","best"};
static int raw_sum, ref_sum, rows, checked;
static int smaller(int a,int b) { return a < b ? a : b; }

static void run(const sample *v) {
    if (!v->spec[0] || v->n > LIMIT) return;
    int n;
    uint8_t *src=indep_make_input(v->spec,&n);
    NEED(src && v->n==n && indep_fnv(src,n)==v->hash);
    checked++;
    if (n<2) { NEED(v->sets==0); free(src); return; }
    NEED(v->sets==31);
    int ref=n;
    for (unsigned j=0;j<5;j++)
        if (v->rc[j]>0) ref=smaller(ref,v->rc[j]);
    size_t enc=n59_enc_bytes(n),dec=n59_dec_bytes(n);
    NEED(enc!=SIZE_MAX && dec!=SIZE_MAX);
    void *work=malloc(enc>dec?enc:dec);
    uint8_t *frame=malloc(n+N59_HEADER),*out=malloc(n);
    NEED(work && frame && out);
    const unsigned masks[]={0,15,240,255,768,N59_ALL};
    int sizes[6],modes[6];
    for (unsigned j=0;j<6;j++) {
        size_t len;
        NEED(!n59_pack(src,n,frame,n+N59_HEADER,&len,work,enc,masks[j]));
        NEED(len>=N59_HEADER && len<=n+N59_HEADER);
        memset(out,0xa5,n);
        NEED(!n59_unpack(frame,len,out,n,work,dec) && !memcmp(out,src,n));
        modes[j]=frame[3];
        sizes[j]=(int)len;
    }
    NEED(sizes[0]==n+N59_HEADER && modes[0]==8);
    NEED(sizes[5]==smaller(sizes[3],sizes[4]));
    NEED(sizes[3]==smaller(sizes[1],sizes[2]));
    printf("%s\t%016" PRIx64 "\t%d",v->spec,v->hash,n);
    for (unsigned j=0;j<5;j++) printf("\t%d",v->rc[j]);
    printf("\t%d\t%d",ref,sizes[0]);
    for (unsigned j=0;j<5;j++) {
        int z=smaller(n,sizes[j+1]),diff=z-ref;
        stats *s=&score[j];
        s->sum+=z;
        if (diff<0) s->win++;
        else if (diff>0) s->loss++;
        else s->tie++;
        if (diff>s->max) { s->max=diff; strcpy(s->worst,v->spec); }
        printf("\t%d\t%d\t%d\t%d",sizes[j+1],modes[j+1],z,diff);
    }
    putchar('\n');
    raw_sum+=n; ref_sum+=ref; rows++;
    free(src); free(out); free(frame); free(work);
}

int main(void) {
    char *line=NULL, spec[96];
    size_t cap=0;
    sample v={0};
    printf("input\tfnv\traw\tc18_0\tc18_1\tc18_2\tc18_3\tc18_4\tref\tstore_trial");
    for (unsigned j=0;j<5;j++)
        printf("\t%s_trial\t%s_mode\t%s\t%s_minus_ref",names[j],names[j],names[j],names[j]);
    putchar('\n');
    while (getline(&line,&cap,stdin)>=0) {
        if (!strncmp(line,"input ",6)) {
            run(&v);
            v=(sample){0};
            NEED(sscanf(line,"input %95s n=%d fnv=%" SCNx64,v.spec,&v.n,&v.hash)==3 && v.n>=0);
        } else if (!strncmp(line,"c18 ",4)) {
            unsigned set;
            int rc;
            NEED(sscanf(line,"c18 %95s set=%u rc=%d",spec,&set,&rc)==3);
            NEED(!strcmp(spec,v.spec) && set<5 && !(v.sets&(1u<<set)));
            NEED(rc==-3 || rc>0);
            v.sets|=1u<<set; v.rc[set]=rc;
        }
    }
    NEED(feof(stdin) && !ferror(stdin));
    run(&v);
    free(line);
    NEED(checked==33 && rows==30);
    fprintf(stderr,"%d hashes, %d comparisons, %d round trips. raw=%d ref=%d\n",checked,rows,rows*6,raw_sum,ref_sum);
    for (unsigned i=0;i<5;i++) {
        stats *s=&score[i];
        fprintf(stderr,"%s=%d, W/L/T=%d/%d/%d, worst=%+d %s\n",names[i],s->sum,
                s->win,s->loss,s->tie,s->max,s->worst);
    }
}
