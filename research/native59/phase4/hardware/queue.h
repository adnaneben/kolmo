/* SPDX-License-Identifier: Apache-2.0
 * Opt-in fused lookup and move-to-front for Phase 3 positions().
 * All paths read only initialized live entries. Build for a supported
 * target ISA or use the portable path. No runtime feature detection. */
#ifndef KOLMO_P4_BYTE_QUEUE_H
#define KOLMO_P4_BYTE_QUEUE_H
#include <stdint.h>
#ifndef P4_QUEUE_SIMD
#define P4_QUEUE_SIMD 0
#endif

/* Zero disables the low-alphabet cutoff. */
#ifndef P4_QUEUE_MIN_LIVE
#define P4_QUEUE_MIN_LIVE 0
#endif

#if P4_QUEUE_SIMD && defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#define P4_QUEUE_NAME "neon"
#define P4_QUEUE_NEON 1
#elif P4_QUEUE_SIMD && defined(__SSE2__) && (defined(__clang__) || defined(__GNUC__))
#include <immintrin.h>
#if defined(__AVX512BW__) && defined(__AVX512F__)
#define P4_QUEUE_NAME "avx512bw"
#define P4_QUEUE_AVX512 1
#elif defined(__AVX2__)
#define P4_QUEUE_NAME "avx2"
#define P4_QUEUE_AVX2 1
#else
#define P4_QUEUE_NAME "sse2"
#define P4_QUEUE_SSE2 1
#endif
#else
#define P4_QUEUE_NAME "scalar"
#endif

/* q[0..*live) is a permutation of a subset of the byte alphabet.
 * Return the original rank of x or zero if it was absent. */
static inline uint8_t p4_promote(uint8_t *q, uint8_t x, unsigned *live) {
    unsigned i=0,n=*live;
    uint8_t carry=x;
#if P4_QUEUE_MIN_LIVE > 0
    unsigned limit=n < P4_QUEUE_MIN_LIVE ? 0 : n;
#else
    unsigned limit=n;
#endif
    (void)limit;  /* Unused in portable builds. */
#if defined(P4_QUEUE_NEON)
    static const uint8_t lane[16]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
    uint8x16_t ids=vld1q_u8(lane), key=vdupq_n_u8(x), previous=key;
    for (;i+16<=limit;i+=16) {
        uint8x16_t v=vld1q_u8(q+i), equal=vceqq_u8(v,key);
        uint8x16_t moved=vextq_u8(previous,v,15);
        unsigned k=vminvq_u8(vorrq_u8(ids,vmvnq_u8(equal)));
        if (k!=255) {
            uint8x16_t mask=vcleq_u8(ids,vdupq_n_u8((uint8_t)k));
            vst1q_u8(q+i,vbslq_u8(mask,moved,v));
            return (uint8_t)(i+k);
        }
        vst1q_u8(q+i,moved);
        previous=v;
    }
    carry=vgetq_lane_u8(previous,15);
#elif defined(P4_QUEUE_AVX512)
    __m512i key=_mm512_set1_epi8((char)x), previous=key;
    for (;i+64<=limit;i+=64) {
        __m512i v=_mm512_loadu_si512(q+i);
        __m512i bridge=_mm512_alignr_epi32(v,previous,12);
        __m512i moved=_mm512_alignr_epi8(v,bridge,15);
        uint64_t hits=_mm512_cmpeq_epi8_mask(v,key);
        if (hits) {
            _mm512_mask_storeu_epi8(q+i,hits^(hits-1),moved);
            return (uint8_t)(i+__builtin_ctzll(hits));
        }
        _mm512_storeu_si512(q+i,moved);
        previous=v;
    }
    carry=(uint8_t)((unsigned)_mm_extract_epi16(_mm512_extracti32x4_epi32(previous,3),7)>>8);
#elif defined(P4_QUEUE_AVX2)
    const __m256i ids=_mm256_setr_epi8(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,
                                      16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31);
    __m256i key=_mm256_set1_epi8((char)x), previous=key;
    for (;i+32<=limit;i+=32) {
        __m256i v=_mm256_loadu_si256((const void *)(q+i));
        __m256i bridge=_mm256_permute2x128_si256(previous,v,0x21);
        __m256i moved=_mm256_alignr_epi8(v,bridge,15);
        unsigned hits=(unsigned)_mm256_movemask_epi8(_mm256_cmpeq_epi8(v,key));
        if (hits) {
            unsigned k=(unsigned)__builtin_ctz(hits);
            __m256i mask=_mm256_cmpgt_epi8(_mm256_set1_epi8((char)(k+1)),ids);
            _mm256_storeu_si256((void *)(q+i),_mm256_blendv_epi8(v,moved,mask));
            return (uint8_t)(i+k);
        }
        _mm256_storeu_si256((void *)(q+i),moved);
        previous=v;
    }
    carry=(uint8_t)_mm256_extract_epi8(previous,31);
#elif defined(P4_QUEUE_SSE2)
    const __m128i ids=_mm_setr_epi8(0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15);
    __m128i key=_mm_set1_epi8((char)x), previous=key;
    for (;i+16<=limit;i+=16) {
        __m128i v=_mm_loadu_si128((const void *)(q+i));
        __m128i moved=_mm_or_si128(_mm_srli_si128(previous,15),_mm_slli_si128(v,1));
        unsigned hits=(unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(v,key));
        if (hits) {
            unsigned k=(unsigned)__builtin_ctz(hits);
            __m128i mask=_mm_cmpgt_epi8(_mm_set1_epi8((char)(k+1)),ids);
            __m128i value=_mm_or_si128(_mm_and_si128(mask,moved),_mm_andnot_si128(mask,v));
            _mm_storeu_si128((void *)(q+i),value);
            return (uint8_t)(i+k);
        }
        _mm_storeu_si128((void *)(q+i),moved);
        previous=v;
    }
    carry=(uint8_t)((unsigned)_mm_extract_epi16(previous,7)>>8);
#endif
    for (;i<n;++i) {
        uint8_t old=q[i];
        q[i]=carry;
        if (old==x) return (uint8_t)i;
        carry=old;
    }
    /* A full permutation always contains x. */
    if (n<256) {
        q[n]=carry;
        *live=n+1;
    }
    return 0;
}
#endif
