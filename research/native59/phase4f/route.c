/* SPDX-License-Identifier: Apache-2.0 */
#include "route.h"

enum {
    WINDOWS = 256,
    WIDTH = F4_SAMPLE_MAX / WINDOWS,
    CONTEXTS = WINDOWS * (WIDTH - 3)
};

/* A bounded sample of contiguous windows preserves short contexts. Compare
 * the two halves through coarse byte classes. For a recurrence, look up
 * only the last 4-byte word ending in the same 10-bit suffix and require
 * all four bytes to agree. No pointer or alignment-sensitive loads. */
static unsigned mag(int d) {
    unsigned m = (uint8_t)d;
    return m <= 128 ? m : 256 - m;
}

static void features(const uint8_t *x, size_t n, struct f4_plan *p) {
    uint16_t hist[256] = {0};
    uint32_t word[1024] = {0};
    int drift[16] = {0};
    p->sample = F4_SAMPLE_MAX;
    for (unsigned j = 0; j < WINDOWS; j++) {
        /* A triangular progression times an odd step staggers the offset
         * within each stratum so periodic data cannot fix one byte lane. */
        unsigned phase = (j * (j+1) / 2 * 40503u) & 65535;
        size_t offset = (size_t)(((uint64_t)phase * (n / WINDOWS - WIDTH)) >> 16);
        const uint8_t *s = x + (size_t)((uint64_t)n * j / WINDOWS) + offset;
        uint32_t gram = 0;
        for (unsigned i = 0; i < WIDTH; i++) {
            unsigned c = s[i];
            p->live += hist[c] == 0;
            p->energy += 2u * hist[c]++ + 1;
            drift[c >> 4] += j < WINDOWS/2 ? 1 : -1;
            p->zeros += !c;
            int space = c == ' ' || c == '\t' || c == '\n' || c == '\r';
            p->plain += space || (c >= 33 && c <= 126);
            p->spaces += space;
            p->letters += (c | 32) >= 'a' && (c | 32) <= 'z';
            p->punctuation += c == ',' || c == ':' || c == '"' || c == ';' || c == '=';
            gram = (gram << 8) | c;
            if (i < 3) continue;
            unsigned slot = gram & 1023;
            p->recurring += gram && word[slot] == gram;
            word[slot] = gram;
            unsigned d = mag((int)c - s[i-1]);
            unsigned m = mag((int)c - (s[i-1] + s[i-2] + s[i-3] + 1) / 3);
            p->equal += d == 0;
            p->distance += d;
            p->delta_sq += d*d;
            p->mean_sq += m*m;
        }
    }
    for (unsigned i = 0; i < 16; i++)
        p->drift += drift[i] < 0 ? -drift[i] : drift[i];
}

/* Flat byte histograms also occur in copied noise. Probe eight four-byte
 * pairs at each lag before declining. At most 12 dyadic lags and 4 divisor
 * lags, stopping on one exact match. No frame or transform is attempted. */
static int match(const uint8_t *x, size_t n, size_t lag, struct f4_plan *p) {
    for (unsigned j = 0; j < 8; j++) {
        size_t pos = (n - lag - 4) * j / 7;
        unsigned diff = 0;
        for (unsigned k = 0; k < 4; k++)
            diff |= x[pos+k] ^ x[pos+lag+k];
        p->probes += 8;
        if (!diff) return 1;
    }
    return 0;
}
static int repeated(const uint8_t *x, size_t n, struct f4_plan *p) {
    for (size_t lag = 2048; lag <= (4u << 20) && lag <= n/2; lag *= 2)
        if (match(x, n, lag, p)) return 1;
    for (unsigned k = 2; k <= 5; k++)
        if (match(x, n, n/k, p)) return 1;
    return 0;
}

struct f4_plan f4_plan(const uint8_t *x, size_t n, int allow_model) {
    struct f4_plan p = {.arm = F4_RAW, .reason = F4_SHORT, .confidence = F4_HIGH};
    if (!x || n < 32 || n > F4_MAX) return p;
    p.arm = n < 64 ? 1 : 3;
    p.reason = F4_FALLBACK;
    p.confidence = F4_LOW;
    if (n < F4_SAMPLE_MAX) return p;
    features(x, n, &p);
    if (p.energy <= 71680 && !p.recurring && p.distance >= 48*CONTEXTS &&
        !repeated(x, n, &p)) {
        p.arm = F4_RAW;
        p.reason = F4_DIFFUSE;
        p.confidence = F4_MEDIUM;
    } else if (allow_model && n <= F4_MODEL_MAX && p.live >= 24 &&
               p.plain >= 2560 && p.plain + p.zeros >= 3072 &&
               p.letters >= 256 && (p.spaces >= 64 || p.punctuation >= 128) &&
               p.recurring < 2048) {
        p.arm = F4_MODEL;
        p.reason = F4_TEXT;
        p.confidence = p.plain >= 3968 ? F4_HIGH : F4_MEDIUM;
    } else if (p.live >= 96 && p.distance <= 12*CONTEXTS) {
        p.arm = p.mean_sq < p.delta_sq ? 5 : 4;
        p.reason = F4_SMOOTH;
        p.confidence = F4_MEDIUM;
    } else if (n > (1u << 20) && n <= (4u << 20) && p.drift >= 1536 &&
               p.recurring < 512 && p.live >= 128) {
        p.arm = 0;
        p.reason = F4_SHIFT;
        p.confidence = F4_LOW;
    }
    return p;
}

int f4_select(const uint8_t *x, size_t n, int allow_model) {
    return f4_plan(x, n, allow_model).arm;
}
