/* SPDX-License-Identifier: Apache-2.0 */
/* Compile behind the original E0 in scratch. Test-only refit of already
   verified paths, using the original tie and depth rules. */
#include "e.c"

size_t work_bytes(void) { return sizeof(Work); }

unsigned refit_charge(const byte *p, u32 base, u32 span,
                      const Edge *backwards, u32 count) {
    Model m;
    if (!count || count>span || span>CHUNK || base>LIMIT-span) return 0;
    u32 done=0;
    for (u32 j=count; j; --j) {
        Edge e=backwards[j-1];
        if (!e.len || e.len>span-done || e.d>base+done) return 0;
        if (e.d && (e.len<2 || match(p,base+done,e.d,e.len)!=e.len)) return 0;
        done+=e.len;
    }
    if (done!=span) return 0;
    fit(&m,backwards,count,p,base);
    return charge(&m);
}
