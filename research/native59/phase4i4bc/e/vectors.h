// SPDX-License-Identifier: Apache-2.0
// Exposed mechanism panel. All positions below 65537. No fresh-panel generator.
#ifndef E_VECTORS_H
#define E_VECTORS_H
#include <stdint.h>
#include <stddef.h>
enum { EV=12, WIT=3, LIMIT=65537 };
static const struct EVec { size_t n; int sub; } vec[EV]={
    {4095,1},{4096,1},{4097,1},{4097,2},
    {4096,2},{4095,2},{65535,1},{65536,1},
    {65537,1},{65535,2},{65536,2},{65537,2}
};
static void make_vector(unsigned id, uint8_t *dst) {
    size_t n=vec[id].n;
    uint32_t x=UINT32_C(0x92c6c1b7) ^ (id * UINT32_C(0x51f721));
    unsigned col=0, lane=0, width=17;
    for(size_t i=0;i<n;i++) {
        x ^= x<<13; x ^= x>>17; x ^= x<<5;
        uint32_t pattern=((lane*911+col*73) ^ (col<<5)) + 3*(lane%11);
        uint8_t byte=(uint8_t)(col<6 ? UINT32_C(0xcb) + col : pattern);
        if(id==9 || n-i<=97 || (x & 63)==11) byte=(uint8_t)(x>>19);
        dst[i]=byte;
        if(++col==width) {col=0; lane=(lane+7)%23; width=17+(lane%9);}
    }
}
#endif
