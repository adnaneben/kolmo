/* SPDX-License-Identifier: Apache-2.0
 * Reflected CRC-32C. Internal state is uncomplemented between spans.
 * This protects against accidental corruption, not malicious changes. */
#ifndef N59_P4_INTEGRITY_H
#define N59_P4_INTEGRITY_H
#include <stdint.h>
#include <string.h>

static inline uint32_t p4_soft(uint32_t h, const uint8_t *p, size_t n) {
    /* Entry i is i advanced four reflected steps with polynomial 82f63b78. */
    static const uint32_t t[16]={
        0x00000000,0x105ec76f,0x20bd8ede,0x30e349b1,
        0x417b1dbc,0x5125dad3,0x61c69362,0x7198540d,
        0x82f63b78,0x92a8fc17,0xa24bb5a6,0xb21572c9,
        0xc38d26c4,0xd3d3e1ab,0xe330a81a,0xf36e6f75};
    while(n--) {
        h ^= *p++;
        h = (h>>4)^t[h&15];
        h = (h>>4)^t[h&15];
    }
    return h;
}
#if !defined(P4_SCALAR) && defined(__aarch64__) && defined(__ARM_FEATURE_CRC32) && defined(__AARCH64EL__)
#include <arm_acle.h>
static uint32_t p4_arm(uint32_t h, const uint8_t *p, size_t n) {
    while(n>=8) {
        uint64_t x;
        memcpy(&x,p,8);
        h=__crc32cd(h,x);
        p+=8; n-=8;
    }
    while(n--) h=__crc32cb(h,*p++);
    return h;
}
#define p4_crc p4_arm
#elif !defined(P4_SCALAR) && defined(__x86_64__) && (defined(__clang__) || defined(__GNUC__))
#include <nmmintrin.h>
__attribute__((target("sse4.2")))
static uint32_t p4_sse(uint32_t h, const uint8_t *p, size_t n) {
    while(n>=8) {
        uint64_t x;
        memcpy(&x,p,8);
        h=(uint32_t)_mm_crc32_u64(h,x);
        p+=8; n-=8;
    }
    while(n--) h=_mm_crc32_u8(h,*p++);
    return h;
}
static uint32_t p4_crc(uint32_t h, const uint8_t *p, size_t n) {
    return __builtin_cpu_supports("sse4.2")?p4_sse(h,p,n):p4_soft(h,p,n);
}
#else
#define p4_crc p4_soft
#endif

static inline uint32_t p4_check(const uint8_t *frame, size_t payload, const uint8_t *raw, size_t n) {
    uint32_t h=p4_crc(UINT32_MAX,frame,20);
    h=p4_crc(h,frame+24,payload);
    return ~p4_crc(h,raw,n);
}
#endif
