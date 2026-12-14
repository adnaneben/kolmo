/* SPDX-License-Identifier: Apache-2.0
 * Input SA and primary are trusted, supplied by the same sorter.
 * Launch one thread per destination, no atomics or block barriers. */
#ifdef __METAL_VERSION__
#include <metal_stdlib>
using namespace metal;
kernel void n59_gather(device const uchar *src [[buffer(0)]],
                       device const uint *sa [[buffer(1)]],
                       device uchar *out [[buffer(2)]],
                       constant uint *args [[buffer(3)]],
                       uint i [[thread_position_in_grid]])
#else
static void n59_gather(const uint8_t *src,const uint32_t *sa,uint8_t *out,
                       const uint32_t *args,uint32_t i)
#endif
{
    if (i>=args[0]) return;
    if (!i) out[0]=src[args[0]-1];
    else out[i]=src[sa[i-(i<args[1])]-1];
}
