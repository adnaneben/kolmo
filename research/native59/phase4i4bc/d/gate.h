/* SPDX-License-Identifier: Apache-2.0
 * Included only in the pinned, disposable research overlay. */
typedef struct { unsigned ascii, short_hits, long_hits; } d_counts;

static int d_choose8(const uint8_t *t, size_t n, d_counts *c) {
    uint64_t seen[2048] = {0};
    if (n < 8192) return 0;
    for (size_t k = 0; k < 8; ++k) {
        const uint8_t *p = t + k * (n / 8);
        for (size_t j = 0; j < 512; ++j, ++p) {
            uint32_t key = (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16;
            uint32_t continuation = (uint32_t)p[3] | (uint32_t)p[4]<<8 |
                (uint32_t)p[5]<<16 | (uint32_t)p[6]<<24;
            uint32_t slot = (key * UINT32_C(2654435761)) >> 21;
            uint64_t value = key | ((uint64_t)continuation << 24) | (UINT64_C(1)<<56);
            uint64_t diff = seen[slot] ^ value;
            c->ascii += (*p >= 32 && *p <= 126) || *p == 9 || *p == 10 || *p == 13;
            c->short_hits += (diff & UINT64_C(0x100000000ffffff)) == 0;
            c->long_hits += diff == 0;
            seen[slot] = value;
        }
    }
    return c->ascii*10 >= 9*4096 && c->short_hits*10 >= 4096 &&
           c->long_hits*10 <= 3*c->short_hits;
}
