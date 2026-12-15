/* SPDX-License-Identifier: Apache-2.0
 * One bounded evidence window. One caller-local 1024-byte table.
 * get32 reads unaligned little-endian words. Return confirmed hits only. */
static unsigned bc_repeat_hits(const uint8_t *x) {
    uint16_t last[512] = {0};
    unsigned hits = 0;
    for (unsigned i = 0; i <= 1024-8; ++i) {
        uint32_t h = get32(x+i)*UINT32_C(2654435761) ^
                     get32(x+i+4)*UINT32_C(2246822519);
        unsigned slot = (unsigned)(h>>23);
        uint16_t p = last[slot];
        if (p && memcmp(x+i,x+(p-1),8)==0) ++hits;
        last[slot] = (uint16_t)(i+1);
    }
    return hits;
}
