    /* SPDX-License-Identifier: Apache-2.0
     * Research replacement for the last part of kolmo_krans_compress_lim.
     * Same rANS recurrence and byte order as src/algo/krans.c.
     * Separate in and out; the entire destination capacity is scratch. */
    const size_t floor = o + 4 * KR_N + 5 * (KR_N - 1);
    if (floor > cap) return 0;
    size_t tail = cap;
    uint32_t state[KR_N], len[KR_N];
    /* Lane k only depends on positions k, k+8, ... . Prepending lanes
       in reverse order leaves their bytes in ascending lane order. */
    for (unsigned k = KR_N; k-- > 0;) {
        const size_t end = tail;
        uint32_t v = KR_L;
        size_t symbols = n / KR_N + (k < n % KR_N);
        while (symbols) {
            unsigned s = in[--symbols * KR_N + k];
            uint32_t fs = f[s];
            if (v >= ((KR_L >> KR_PB) << 16) * fs) {
                if (tail - floor < 2) return 0;
                tail -= 2;
                out[tail] = (uint8_t)(v >> 8);
                out[tail + 1] = (uint8_t)v;
                v >>= 16;
            }
            uint32_t q = (uint32_t)(((uint64_t)v * rcp[s]) >> 44);
            v = (q << KR_PB) + (v - q * fs) + c0[s];
        }
        if (end - tail > UINT32_MAX) return 0;
        len[k] = (uint32_t)(end - tail);
        state[k] = v;
    }
    for (unsigned k = 0; k < KR_N; k++)
        for (unsigned shift = 0; shift < 32; shift += 8)
            out[o++] = (uint8_t)(state[k] >> shift);
    for (unsigned k = 0; k < KR_N - 1; k++) o += kr_put_uv(out + o, len[k]);
    memmove(out + o, out + tail, cap - tail);
    return o + (cap - tail);
}
