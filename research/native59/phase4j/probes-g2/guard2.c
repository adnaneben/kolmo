/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-24 (lane G2): new file, a probe, not codec code. Runs frame.c's lite split guard, version 2 (included
 * whole, built with -DP4J_G2_PROBE), on input files: per file one line
 *   name n lane_L_count count keep two/one-1 own64_all b0 b1 b8 late ms
 * where count is j_enc_split(x, n, lite) (what the encoder plans) and keep the guard's own answer (asked here even
 * where lane L cuts). G2_SPARE=1 takes the static G2Mem (the path taken when the mapping fails; nit N2).
 * G2_THREADS=k runs the guard on k threads at once and checks that the answers agree (TSan, the spare's mutex).
 * G2_ONLYREAD=1 reads the files and stops; G2_BASE=1 does all but the guard (lane L's rule twice): the baseline of
 * probes-g2/cost2.sh. The guard runs twice per file here (in j_enc_split() for lite, then for this line) when lane L
 * gives one block.
 *   guard2 FILE...      build: probes-g2/build_guard2.sh OUT */
#include "../frame.c"
#include <stdio.h>
#include <time.h>
typedef struct { const uint8_t *x; size_t n; int keep; G2Stat st; pthread_t th; } G2Job;
static void *g2_job(void *a) { G2Job *j=a; j->keep=lite_keep_one_stat(j->x,j->n,&j->st); return NULL; }
static double ms_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; }
int main(int argc,char **argv) {
    g2_force_spare=getenv("G2_SPARE")!=NULL;
    int onlyread=getenv("G2_ONLYREAD")!=NULL;
    for(int a=1;a<argc;a++) {
        FILE *fp=fopen(argv[a],"rb"); if(!fp) { perror(argv[a]); return 2; }
        fseek(fp,0,SEEK_END); size_t n=(size_t)ftell(fp); fseek(fp,0,SEEK_SET);
        uint8_t *x=malloc(n?n:1); if(!x || fread(x,1,n,fp)!=n) return 2;
        fclose(fp);
        if(onlyread) { unsigned s=0; for(size_t i=0;i<n;i+=4096) s+=x[i]; printf("%s %zu read %u\n",argv[a],n,s&1); free(x); continue; }
        if(n<=J_BIG || n>J_ONE) { printf("%s %zu outside\n",argv[a],n); free(x); continue; }
        if(getenv("G2_THREADS")) { /* the guard on k threads at once: every answer and estimate must agree */
            int k=atoi(getenv("G2_THREADS")); if(k<1 || k>16) k=4;
            G2Job jb[16];
            for(int i=0;i<k;i++) { jb[i].x=x; jb[i].n=n; if(pthread_create(&jb[i].th,NULL,g2_job,&jb[i])) return 3; }
            for(int i=0;i<k;i++) pthread_join(jb[i].th,NULL);
            int same=1;
            for(int i=1;i<k;i++) same&=jb[i].keep==jb[0].keep && jb[i].st.one==jb[0].st.one && jb[i].st.two==jb[0].st.two;
            printf("%s %zu threads %d spare %d keep %d %s\n",argv[a],n,k,g2_force_spare,jb[0].keep,same?"same":"DIFFERENT");
            free(x); if(!same) return 4;
            continue;
        }
        if(getenv("G2_BASE")) { /* the same work without the guard: lane L's rule twice */
            unsigned c1=j_enc_split(x,n,B4_PJM_MIX),c2=j_enc_split(x,n,B4_PJM_MIX);
            printf("%s %zu base %u\n",argv[a],n,c1+c2); free(x); continue;
        }
        unsigned lanel=j_enc_split(x,n,B4_PJM_MIX),count=j_enc_split(x,n,B4_PJM_LITE);
        G2Stat st; double t0=ms_now(); int keep=lite_keep_one_stat(x,n,&st); double t1=ms_now();
        unsigned all=0,late=0; for(unsigned b=0;b<16;b++) all+=st.o64[b]; for(unsigned b=9;b<16;b++) late+=st.o64[b];
        const char *nm=strrchr(argv[a],'/'); nm=nm?nm+1:argv[a];
        printf("%s %zu %u %u %d %.4f %.3f %.3f %.3f %.3f %.3f %.2f\n",nm,n,lanel,count,keep,
               (double)st.two/(double)st.one-1,all/65536.0,st.o64[0]/4096.0,st.o64[1]/4096.0,st.o64[8]/4096.0,
               late/(7*4096.0),t1-t0);
        if(getenv("G2_COUNTS")) fprintf(stderr,"tagmatch %lu hits %lu notes %lu max %lu ge64 %lu\n",g2_count[0],g2_count[1],g2_count[2],g2_count[3],g2_count[4]);
        free(x);
    }
    return 0;
}
