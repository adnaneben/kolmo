/* SPDX-License-Identifier: Apache-2.0
 * Include the implementation only in this white-box test so allocation
 * probes and separately resealed malformed frames exercise the real paths. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif

static int deny;
static size_t peak;
static void *live;
static void *audit_calloc(size_t n, size_t size) {
    assert(!live && n == 1);
    if (deny) return NULL;
    if (size > peak) peak = size;
    return live = calloc(n, size);
}
static void audit_free(void *p) {
    assert(live && p == live);
    live = NULL;
    free(p);
}

#define calloc audit_calloc
#define free audit_free
#include "model.c"
#undef calloc
#undef free

static unsigned trial[3], malformed, sealed, failures;
static uint32_t state = UINT32_C(271828182);
static uint32_t number(void) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void assert_invalid(uint8_t *wire, size_t z, uint8_t *out, size_t n,
                           int reseal) {
    memset(out, 0x5c, n + 1);
    if (reseal) {
        put32(wire + 12, frame_crc(wire, z));
        ++sealed;
    }
    assert(m4_unpack(wire, z, out, n) != 0);
    assert(out[n] == 0x5c && !live);
    ++malformed;
}

static void damage(const uint8_t *original, size_t z, uint8_t *wire, uint8_t *out,
                   size_t n) {
    memcpy(wire, original, z);
    for (size_t i = 0; i < z; ++i) {
        wire[i] ^= (uint8_t)(1u << (i % 8));
        assert_invalid(wire, z, out, n, 0);
        wire[i] = original[i];
        assert_invalid(wire, i, out, n, 0);
    }
    for (size_t i = M4_HEADER; i < z; ++i) {
        wire[i] ^= (uint8_t)(1u << (i % 8));
        assert_invalid(wire, z, out, n, 1);
        wire[i] = original[i];
        assert_invalid(wire, i, out, n, 1);
    }
    wire[z] = 0;
    assert_invalid(wire, z + 1, out, n, 1);
    for (unsigned i = 0; i < 12; ++i) {
        wire[i] ^= 192;
        assert_invalid(wire, z, out, n, 1);
        wire[i] = original[i];
    }
}

static void check(const uint8_t *x, size_t n, unsigned variant, int corrupt) {
    size_t cap = m4_bound(n);
    uint8_t *w = malloc(cap + 1), *copy = malloc(cap + 1), *out = malloc(n + 1);
    assert(w && copy && out);
    w[cap] = 0x63;
    peak = 0;
    size_t z = m4_pack_variant(x, n, w, cap, variant);
    assert(z >= M4_HEADER && z <= cap && w[cap] == 0x63 && !live);
    assert(peak <= m4_encode_heap(n));
    unsigned method = w[7] >> 6;
    assert(method == M4_RAW || method == variant);
    ++trial[method];
    peak = 0;
    out[n] = 0xdc;
    assert(!m4_unpack(w, z, out, n) && !memcmp(out, x, n));
    assert(out[n] == 0xdc && peak <= m4_decode_heap(n) && !live);
    /* Emit a counted stream for independent SHA-256 checks. */
    uint8_t lengths[8];
    put32(lengths, (uint32_t)n);
    put32(lengths + 4, (uint32_t)z);
    assert(fwrite(lengths, 1, 8, stdout) == 8);
    assert(fwrite(x, 1, n, stdout) == n);
    assert(fwrite(w, 1, z, stdout) == z);
    assert(fwrite(out, 1, n, stdout) == n);
    memset(copy, 0x8a, cap + 1);
    size_t exact = variant == M4_MIX ? m4_pack(x, n, copy, z)
                                    : m4_pack_variant(x, n, copy, z, variant);
    assert(exact == z && !memcmp(w, copy, z) && copy[z] == 0x8a && !live);
    memset(copy, 0xb5, cap + 1);
    assert(!m4_pack_variant(x, n, copy, z - 1, variant));
    assert(copy[z - 1] == 0xb5 && !live);
    assert(m4_unpack(w, z, out, n + 1) != 0);
    if (n > 4) {
        deny = 1;
        assert(!m4_pack_variant(x, n, copy, cap, variant));
        ++failures;
        if (method != M4_RAW) {
            assert(m4_unpack(w, z, out, n) != 0);
            ++failures;
        }
        deny = 0;
    }
    if (corrupt) damage(w, z, copy, out, n);
    free(w);
    free(copy);
    free(out);
}

int main(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
    uint8_t tiny[32];
    assert(m4_bound(0) == 16 && m4_bound(M4_MAX) == M4_MAX + M4_HEADER);
    assert(!m4_bound(M4_MAX + 1) && !m4_bound(SIZE_MAX));
    assert(m4_encode_heap(SIZE_MAX) == SIZE_MAX && m4_decode_heap(M4_MAX + 1) == SIZE_MAX);
    assert(!m4_pack(NULL, 1, tiny, sizeof tiny) && !m4_pack(tiny, 1, NULL, 32));
    assert(m4_pack(NULL, 0, tiny, 16) == 16 && !m4_unpack(tiny, 16, NULL, 0));
    assert(m4_unpack(NULL, 16, NULL, 0) != 0 && m4_unpack(tiny, 16, NULL, 1) != 0);
    assert(!m4_pack(tiny, M4_MAX + 1, tiny, SIZE_MAX));
    assert(m4_unpack(tiny, SIZE_MAX, tiny, SIZE_MAX) != 0);
    assert(!m4_pack_variant(NULL, 0, tiny, sizeof tiny, 0));
    assert(!m4_pack_variant(NULL, 0, tiny, sizeof tiny, 3));
    assert(~crc(UINT32_MAX, (const uint8_t *)"123456789", 9) == UINT32_C(0xe3069283));
    uint8_t buf[65537];
    for (unsigned variant = 1; variant <= 2; ++variant) {
        for (unsigned n = 0; n < 80; ++n) {
            for (unsigned j = 0; j < n; ++j) buf[j] = (uint8_t)number();
            check(buf, n, variant, n == 63);
            memset(buf, 0, n);
            check(buf, n, variant, n == 64);
        }
        const unsigned length[] = {255, 256, 257, 4095, 4096, 4097, 8191,
                                   8192, 8193, 16385, 32769, 65537};
        for (size_t i = 0; i < sizeof length / sizeof *length; ++i) {
            size_t n = length[i];
            for (size_t j = 0; j < n; ++j) {
                unsigned r = number();
                buf[j] = (uint8_t)(j >= 1024 && r % 5 ? buf[j - 1024] : (r & 15));
            }
            check(buf, n, variant, i == 1);
            memset(buf, 231, n);
            check(buf, n, variant, i == 11);
        }
    }
    assert(!live && trial[0] && trial[1] && trial[2]);
    fprintf(stderr, "raw=%u backoff=%u mix=%u malformed=%u resealed=%u allocation_failures=%u\n",
            trial[0], trial[1], trial[2], malformed, sealed, failures);
    return 0;
}
