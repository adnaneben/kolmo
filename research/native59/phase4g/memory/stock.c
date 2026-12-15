/* SPDX-License-Identifier: Apache-2.0
 * Uninstrumented T1 reference. Only open trusted files from this test.
 * No admission of external files or interpretation as public containers. */
#define kolmo_crc32c stock_crc32c
#include "stock-prefix.h"
#include "../../phase4cdef/exchange.h"
#include <assert.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

int main(int argc, char **argv) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND,0));
    assert(qos_class_self()==QOS_CLASS_BACKGROUND);
#endif
    assert(argc==7);
    size_t raw=strtoul(argv[1],NULL,10), n=strtoul(argv[2],NULL,10);
    size_t z=strtoul(argv[3],NULL,10), cap=strtoul(argv[4],NULL,10);
    size_t extra=strtoul(argv[5],NULL,10), flag=strtoul(argv[6],NULL,10);
    assert(raw<=X4_MAX && n<=X4_MAX && z<=x4_bound(n) && z>=X4_HEADER);
    assert((!flag && raw==n) || (flag==4 && n<=raw+TBL_SLACK(raw)));
    assert(extra<cap);
    uint8_t *frame=malloc(z), *out=malloc(raw);
    uint8_t *stream=flag?malloc(raw+TBL_SLACK(raw)+64):out;
    assert(frame && stream && out);
    assert(fread(frame,1,z,stdin)==z && fgetc(stdin)==EOF && !ferror(stdin));
    size_t need=x4_decode_heap(frame,z,n,1);
    assert(need<=cap-extra);
    if (need) assert(x4_unpack(frame,z,stream,n,1,need-1));
    assert(!x4_unpack(frame,z,stream,n,1,cap-extra));
    if (flag) {
        assert(!tbl2_decode(stream,n,',',out,raw));
        zs_trim();
        free(stream);
    }
    assert(fwrite(out,1,raw,stdout)==raw && !fflush(stdout));
    free(out);
    free(frame);
}
