/* SPDX-License-Identifier: Apache-2.0
 * Compile the translation unit for the baseline ISA. Optional instructions
 * are isolated in target-specific functions, never enabled globally. */
#include "kernels.h"

#if !defined(E4_PORTABLE) && defined(__aarch64__) && defined(__ARM_NEON)
#  include <arm_neon.h>
#  define E4_ARM 1
#elif !defined(E4_PORTABLE) && defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#  include <immintrin.h>
#  define E4_X86 1
#endif

static void c_delta(const uint8_t *restrict in, uint8_t *restrict out, size_t n) {
    if (n) out[0] = in[0];
    for (size_t i = 1; i < n; ++i) out[i] = (uint8_t)(in[i] - in[i-1]);
}

static void c_restore(uint8_t *p, size_t n) {
    for (size_t i = 1; i < n; ++i) p[i] = (uint8_t)(p[i] + p[i-1]);
}

static size_t c_prefix(const uint8_t *a, const uint8_t *b, size_t n) {
    size_t i = 0;
    while (i < n && a[i] == b[i]) ++i;
    return i;
}

#define OPS(tag) static const struct e4_ops tag = {#tag, tag##_delta, tag##_restore, tag##_prefix}
OPS(c);

#if defined(E4_ARM)
static void neon_delta(const uint8_t *in, uint8_t *out, size_t n) {
    if (!n) return;
    out[0] = in[0];
    size_t i = 1;
    for (; n - i >= 16; i += 16) {
        uint8x16_t x = vld1q_u8(in + i), prev = vld1q_u8(in + i - 1);
        vst1q_u8(out + i, vsubq_u8(x, prev));
    }
    for (; i < n; ++i) out[i] = (uint8_t)(in[i] - in[i-1]);
}

static void neon_restore(uint8_t *p, size_t n) {
    size_t i = 0;
    uint8x16_t zero = vdupq_n_u8(0), carry = zero;
    for (; n - i >= 16; i += 16) {
        uint8x16_t x = vld1q_u8(p + i);
        x = vaddq_u8(x, vextq_u8(zero, x, 15));
        x = vaddq_u8(x, vextq_u8(zero, x, 14));
        x = vaddq_u8(x, vextq_u8(zero, x, 12));
        x = vaddq_u8(x, vextq_u8(zero, x, 8));
        x = vaddq_u8(x, carry);
        vst1q_u8(p + i, x);
        carry = vdupq_laneq_u8(x, 15);
    }
    if (!i) i = 1;
    for (; i < n; ++i) p[i] = (uint8_t)(p[i] + p[i-1]);
}

static size_t neon_prefix(const uint8_t *a, const uint8_t *b, size_t n) {
    size_t i = 0;
    for (; n - i >= 16; i += 16)
        if (vmaxvq_u8(veorq_u8(vld1q_u8(a+i), vld1q_u8(b+i)))) break;
    while (i < n && a[i] == b[i]) ++i;
    return i;
}
OPS(neon);
#endif

#if defined(E4_X86)
static void sse2_delta(const uint8_t *in, uint8_t *out, size_t n) {
    if (!n) return;
    out[0] = in[0];
    size_t i = 1;
    for (; n - i >= 16; i += 16) {
        __m128i x = _mm_loadu_si128((const __m128i_u *)(in+i));
        __m128i y = _mm_loadu_si128((const __m128i_u *)(in+i-1));
        _mm_storeu_si128((__m128i_u *)(out+i), _mm_sub_epi8(x, y));
    }
    for (; i < n; ++i) out[i] = (uint8_t)(in[i] - in[i-1]);
}

static void sse2_restore(uint8_t *p, size_t n) {
    size_t i = 0;
    __m128i carry = _mm_setzero_si128();
    for (; n - i >= 16; i += 16) {
        __m128i x = _mm_loadu_si128((const __m128i_u *)(p+i));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 1));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 2));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 4));
        x = _mm_add_epi8(x, _mm_slli_si128(x, 8));
        x = _mm_add_epi8(x, carry);
        _mm_storeu_si128((__m128i_u *)(p+i), x);
        carry = _mm_set1_epi8((char)(_mm_extract_epi16(x, 7) >> 8));
    }
    if (!i) i = 1;
    for (; i < n; ++i) p[i] = (uint8_t)(p[i] + p[i-1]);
}

static size_t sse2_prefix(const uint8_t *a, const uint8_t *b, size_t n) {
    size_t i = 0;
    for (; n - i >= 16; i += 16) {
        __m128i x = _mm_loadu_si128((const __m128i_u *)(a+i));
        __m128i y = _mm_loadu_si128((const __m128i_u *)(b+i));
        unsigned diff = 0xffffu ^ (unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(x, y));
        if (diff) return i + __builtin_ctz(diff);
    }
    while (i < n && a[i] == b[i]) ++i;
    return i;
}
OPS(sse2);

#define AVX2 __attribute__((target("avx2")))
AVX2 static void avx2_delta(const uint8_t *in, uint8_t *out, size_t n) {
    if (!n) return;
    out[0] = in[0];
    size_t i = 1;
    for (; n - i >= 32; i += 32) {
        __m256i x = _mm256_loadu_si256((const __m256i_u *)(in+i));
        __m256i y = _mm256_loadu_si256((const __m256i_u *)(in+i-1));
        _mm256_storeu_si256((__m256i_u *)(out+i), _mm256_sub_epi8(x, y));
    }
    for (; i < n; ++i) out[i] = (uint8_t)(in[i] - in[i-1]);
}

AVX2 static void avx2_restore(uint8_t *p, size_t n) {
    size_t i = 0;
    __m256i carry = _mm256_setzero_si256(), last = _mm256_set1_epi8(15);
    for (; n - i >= 32; i += 32) {
        __m256i x = _mm256_loadu_si256((const __m256i_u *)(p+i));
        x = _mm256_add_epi8(x, _mm256_slli_si256(x, 1));
        x = _mm256_add_epi8(x, _mm256_slli_si256(x, 2));
        x = _mm256_add_epi8(x, _mm256_slli_si256(x, 4));
        x = _mm256_add_epi8(x, _mm256_slli_si256(x, 8));
        /* The shifts stop at 128-bit lanes. Add the low total to the high lane. */
        __m256i lo = _mm256_permute2x128_si256(x, x, 0x08);
        x = _mm256_add_epi8(x, _mm256_shuffle_epi8(lo, last));
        x = _mm256_add_epi8(x, carry);
        _mm256_storeu_si256((__m256i_u *)(p+i), x);
        carry = _mm256_shuffle_epi8(_mm256_permute2x128_si256(x, x, 0x11), last);
    }
    if (!i) i = 1;
    for (; i < n; ++i) p[i] = (uint8_t)(p[i] + p[i-1]);
}

AVX2 static size_t avx2_prefix(const uint8_t *a, const uint8_t *b, size_t n) {
    size_t i = 0;
    for (; n - i >= 32; i += 32) {
        __m256i x = _mm256_loadu_si256((const __m256i_u *)(a+i));
        __m256i y = _mm256_loadu_si256((const __m256i_u *)(b+i));
        unsigned diff = ~(unsigned)_mm256_movemask_epi8(_mm256_cmpeq_epi8(x, y));
        if (diff) return i + __builtin_ctz(diff);
    }
    while (i < n && a[i] == b[i]) ++i;
    return i;
}
OPS(avx2);

#define AVX512 __attribute__((target("avx512f,avx512bw")))
AVX512 static void avx512bw_delta(const uint8_t *in, uint8_t *out, size_t n) {
    if (!n) return;
    out[0] = in[0];
    size_t i = 1;
    for (; n - i >= 64; i += 64) {
        __m512i x = _mm512_loadu_si512(in+i);
        __m512i y = _mm512_loadu_si512(in+i-1);
        _mm512_storeu_si512(out+i, _mm512_sub_epi8(x, y));
    }
    for (; i < n; ++i) out[i] = (uint8_t)(in[i] - in[i-1]);
}

AVX512 static void avx512bw_restore(uint8_t *p, size_t n) {
    size_t i = 0;
    __m512i carry = _mm512_setzero_si512(), last = _mm512_set1_epi8(15);
    for (; n - i >= 64; i += 64) {
        __m512i x = _mm512_loadu_si512(p+i);
        x = _mm512_add_epi8(x, _mm512_bslli_epi128(x, 1));
        x = _mm512_add_epi8(x, _mm512_bslli_epi128(x, 2));
        x = _mm512_add_epi8(x, _mm512_bslli_epi128(x, 4));
        x = _mm512_add_epi8(x, _mm512_bslli_epi128(x, 8));
        /* For lane totals A B C D, form [0 A B C] + [0 0 A A+B]. */
        __m512i sums = _mm512_shuffle_epi8(x, last);
        __m512i one = _mm512_maskz_shuffle_i32x4(0xfff0, sums, sums, _MM_SHUFFLE(2,1,0,0));
        sums = _mm512_add_epi8(sums, one);
        __m512i two = _mm512_maskz_shuffle_i32x4(0xff00, sums, sums, _MM_SHUFFLE(1,0,0,0));
        x = _mm512_add_epi8(x, _mm512_add_epi8(one, two));
        x = _mm512_add_epi8(x, carry);
        _mm512_storeu_si512(p+i, x);
        carry = _mm512_shuffle_epi8(_mm512_shuffle_i32x4(x, x, 0xff), last);
    }
    if (!i) i = 1;
    for (; i < n; ++i) p[i] = (uint8_t)(p[i] + p[i-1]);
}

AVX512 static size_t avx512bw_prefix(const uint8_t *a, const uint8_t *b, size_t n) {
    size_t i = 0;
    for (; n - i >= 64; i += 64) {
        __m512i x = _mm512_loadu_si512(a+i), y = _mm512_loadu_si512(b+i);
        uint64_t diff = _mm512_cmpneq_epi8_mask(x, y);
        if (diff) return i + __builtin_ctzll(diff);
    }
    while (i < n && a[i] == b[i]) ++i;
    return i;
}
OPS(avx512bw);
#endif

const struct e4_ops *e4_select(enum e4_kind kind) {
#if defined(E4_ARM)
    /* Advanced SIMD is part of the selected AArch64 baseline. */
    if (kind == E4_BEST || kind == E4_NEON) return &neon;
#elif defined(E4_X86)
    /* Compiler runtime checks include OS support for saving vector state.
     * SSE2 is part of the x86-64 baseline. */
    if ((kind == E4_BEST || kind == E4_AVX512BW) &&
        __builtin_cpu_supports("avx2") && __builtin_cpu_supports("avx512f") &&
        __builtin_cpu_supports("avx512bw"))
        return &avx512bw;
    if ((kind == E4_BEST || kind == E4_AVX2) && __builtin_cpu_supports("avx2"))
        return &avx2;
    if (kind == E4_BEST || kind == E4_SSE2) return &sse2;
#endif
    if (kind == E4_BEST || kind == E4_C) return &c;
    return NULL;
}

void e4_delta(const uint8_t *in, uint8_t *out, size_t n) {
    e4_select(E4_BEST)->delta(in, out, n);
}
void e4_restore(uint8_t *data, size_t n) {
    e4_select(E4_BEST)->restore(data, n);
}
size_t e4_prefix(const uint8_t *a, const uint8_t *b, size_t n) {
    return e4_select(E4_BEST)->prefix(a, b, n);
}
