/* SPDX-License-Identifier: Apache-2.0
 * Untimed stock range and archive API exerciser on io_probe.py's generated input only.
 * The private length/name envelope is for process communication, never scored.
 */
#include "kolmo.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

enum { N = 16, MAX_ENTRY = 2048, NAME = 32 };
static void require(int ok) {
    if (!ok) { fprintf(stderr, "bad fixture or response\n"); exit(3); }
}
static void send_bytes(const void *p, size_t n) {
    require(fwrite(p,1,n,stdout)==n);
}
static void pack_dir(const uint8_t *src, size_t n) {
    kolmo_archive_file files[N];
    for (int i=0; i<N; ++i) {
        require(n>=4+NAME);
        size_t len = src[0] | ((unsigned)src[1]<<8);
        require(!src[2] && !src[3] && !src[4+NAME-1] && len<=MAX_ENTRY && len<=n-4-NAME);
        files[i] = (kolmo_archive_file){(const char *)src+4,src+4+NAME,len,0644,1700000000+i};
        src += 4+NAME+len;
        n -= 4+NAME+len;
    }
    require(!n);
    kolmo_params p={0};
    require(!kolmo_params_for_level(1,&p));
    p.mem_limit=1u<<30;
    p.threads=1;
    size_t cap=kolmo_archive_bound(files,N,&p);
    require(cap && cap<=32u<<20);
    uint8_t *dst=malloc(cap);
    require(dst!=NULL);
    kolmo_archive_stats st={0};
    int64_t rc=kolmo_archive_create(files,N,dst,cap,&p,NULL,&st);
    require(rc>0 && (uint64_t)rc<=cap && st.files==N);
    fprintf(stderr,"%" PRId64 " %zu %" PRIu64 " %" PRIu64 " %" PRIu64
            " %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",rc,cap,st.input_bytes,st.chunks,
            st.unique_chunks,st.unique_bytes,st.store_frame,st.table_bytes);
    send_bytes(dst,(size_t)rc);
    free(dst);
}
static void unpack_dir(const uint8_t *src, size_t n) {
    require(kolmo_archive_count(src,n)==N);
    for (int i=0; i<N; ++i) {
        char name[NAME]={0};
        uint8_t data[MAX_ENTRY]={0};
        uint64_t z=0;
        uint32_t mode=0;
        int64_t mtime=0;
        require(!kolmo_archive_stat(src,n,i,name,sizeof name,&z,&mode,&mtime));
        require(z<=sizeof data && mode==0644 && mtime==1700000000+i);
        require(kolmo_archive_extract(src,n,i,data,(size_t)z,1)==(int64_t)z);
        uint8_t len[4]={(uint8_t)z,(uint8_t)(z>>8),0,0};
        send_bytes(len,4);
        send_bytes(name,sizeof name);
        send_bytes(data,(size_t)z);
    }
}
int main(int argc, char **argv) {
#ifdef __APPLE__
    if (pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0) ||
        qos_class_self()!=QOS_CLASS_BACKGROUND) return 9;
#endif
    require(argc==3 || argc==5);
    size_t n=strtoull(argv[2],NULL,10);
    require(n && n<=128u<<20);
    uint8_t *src=malloc(n);
    require(src && fread(src,1,n,stdin)==n && getchar()==EOF);
    kolmo_set_memlimit(1u<<30);
    if (argc==5 && !strcmp(argv[1],"range")) {
        uint8_t dst[65];
        uint64_t off=strtoull(argv[3],NULL,10);
        size_t len=strtoull(argv[4],NULL,10);
        require(len<sizeof dst);
        memset(dst,0x5a,sizeof dst);
        int64_t rc=kolmo_read_range(src,n,off,len,dst,1);
        require(rc<=(int64_t)len && dst[len]==0x5a);
        fprintf(stderr,"%" PRId64 "\n",rc);
        if (rc>0) send_bytes(dst,(size_t)rc);
    } else if (!strcmp(argv[1],"pack")) pack_dir(src,n);
    else if (!strcmp(argv[1],"unpack")) unpack_dir(src,n);
    else require(0);
    free(src);
    return 0;
}
