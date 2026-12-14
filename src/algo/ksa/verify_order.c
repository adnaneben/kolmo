/* Optional linear suffix-order certificate, independent of prefix doubling.
 * SPDX-License-Identifier: Apache-2.0 */
#include "ksa.h"
#include <stdio.h>
#include <stdlib.h>

static int verify(const uint8_t *s, const uint32_t *sa, uint32_t n) {
    uint32_t *rank = calloc(n, sizeof(*rank));
    if (!rank) return -2;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t x = sa[i];
        if (x >= n || rank[x]) { free(rank); return -1; }
        rank[x] = i+1;
    }
    for (uint32_t i = 1; i < n; ++i) {
        uint32_t a = sa[i-1], b = sa[i];
        uint32_t left = a+1 == n ? 0 : rank[a+1];
        uint32_t right = b+1 == n ? 0 : rank[b+1];
        if (s[a] > s[b] || (s[a] == s[b] && left >= right)) {
            free(rank);
            return -1;
        }
    }
    free(rank);
    return 0;
}

static int exercise(uint32_t n, unsigned kind) {
    const size_t bytes = ksa_induced_bytes(n);
    if (bytes == SIZE_MAX) return -1;
    uint8_t *s = malloc(n);
    uint32_t *sa = malloc((size_t)n * sizeof(*sa));
    void *work = malloc(bytes);
    int result = -1;
    if (s && sa && work) {
        uint32_t seed = 183;
        for (uint32_t i = 0; i < n; ++i) {
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            uint8_t c = (uint8_t)(seed >> 24);
            s[i] = kind == 0 ? c : kind == 1 ? c & 3u :
                   kind == 2 ? ((i & 1u) ? c >> 1 : 255u) :
                   kind == 3 ? (uint8_t)(i % 13) : 0;
        }
        result = ksa_induced(s,n,sa,work,bytes);
    }
    free(work);
    if (!result) {
        result = verify(s,sa,n);
        if (!result) {
            /* A swapped adjacent pair must violate the certificate. */
            uint32_t tmp = sa[0]; sa[0] = sa[1]; sa[1] = tmp;
            if (verify(s,sa,n) != -1) result = -1;
        }
    }
    free(sa);
    free(s);
    return result;
}

int main(int argc, char **argv) {
    if (argc > 2) return 2;
    char *end;
    unsigned long n = strtoul(argc == 2 ? argv[1] : "1048577",&end,10);
    if (*end || n < 2 || n > INT32_MAX) return 2;
    for (unsigned k = 0; k < 5; ++k) {
        if (exercise((uint32_t)n,k)) {
            fprintf(stderr,"KSA certificate failed for family %u, length %lu\n",k,n);
            return 1;
        }
    }
    printf("KSA verified five orders and rejected swapped pairs at length %lu\n",n);
    return 0;
}
