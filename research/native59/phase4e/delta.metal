// SPDX-License-Identifier: Apache-2.0
#include <metal_stdlib>
using namespace metal;

kernel void delta(device const uchar *in [[buffer(0)]],
                  device uchar *out [[buffer(1)]],
                  constant uint &n [[buffer(2)]],
                  uint i [[thread_position_in_grid]]) {
    if (i < n) out[i] = uchar(uint(in[i]) - (i ? uint(in[i-1]) : 0u));
}

// Exactly 256 threads per group. Lanes beyond n still meet every barrier.
kernel void local_scan(device uchar *data [[buffer(0)]],
                       device uchar *totals [[buffer(1)]],
                       constant uint &n [[buffer(2)]],
                       uint i [[thread_position_in_grid]],
                       uint j [[thread_index_in_threadgroup]]) {
    threadgroup uchar tile[256];
    uchar x = i < n ? data[i] : 0;
    for (uint span = 1; span < 256; span *= 2) {
        tile[j] = x;
        threadgroup_barrier(mem_flags::mem_threadgroup);
        if (j >= span) x = uchar(x + tile[j-span]);
        threadgroup_barrier(mem_flags::mem_threadgroup);
    }
    if (i < n) data[i] = x;
    if (j == 255) totals[i/256] = x;
}

kernel void add_offsets(device uchar *data [[buffer(0)]],
                        device const uchar *offsets [[buffer(1)]],
                        constant uint &n [[buffer(2)]],
                        uint i [[thread_position_in_grid]]) {
    if (i < n) data[i] = uchar(data[i] + offsets[i/256]);
}
