/* SPDX-License-Identifier: Apache-2.0 */
#include "pair.h"
#include "../../phase3/chains/chains.h"
#include "../../phase3/sort/sort.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t state = 0x6d3cc2e7u;
static uint32_t rnd(void) {
    state ^= state << 13;
    state ^= state >> 17;
    return state ^= state << 5;
}

typedef int (*method)(kolmo_crew *, int, const uint8_t *, uint32_t, uint32_t,
                      const uint32_t *, size_t, uint8_t *, void *, size_t);
static unsigned checks = 0, refused = 0;

static void test(kolmo_crew *crew, int t, uint32_t n, uint32_t step, unsigned family) {
    uint8_t *text = malloc(n), *column = malloc(n), *answer = malloc(n), *out = malloc(n + 2);
    uint32_t rows[256];
    size_t nr = p3_row_count(n, step);
    size_t sb = p3_sort_bytes(n), b3 = p3_chain_bytes(n, t), b4 = p4_pair_bytes(n, t);
    uint8_t *scratch = malloc((sb > b4 ? sb : b4) + 1);
    assert(nr <= 256 && text && column && answer && out && scratch);
    for (unsigned j = 0; j < n; ++j) {
        uint32_t r = rnd();
        text[j] = (uint8_t)(family == 0 ? r : family == 1 ? 129 : family == 2 ?
            ((j & 1) ? 243 : 7) : family == 3 ? ((r & 31) == 0 ? r >> 8 : 0) :
            family == 4 ? r & 7 : family == 5 ? (j < 512 ? j : 255) :
            ((j & 1) ? j >> 1 : j >> 9));
    }
    assert(!p3_sort_sampled(text, n, column, step, rows, nr, scratch, sb));
    out[0] = out[n+1] = 217;
    for (unsigned k = 0; k < 5; ++k) {
        uint32_t index = 0, keep = 0;
        if (k == 1) {
            if (nr < 2) continue;
            index = 1 + rnd() % (nr - 1);
            keep = rows[index];
            rows[index] = rows[0];
        } else if (k == 2) {
            keep = rows[0]; rows[0] = 1 + rnd() % n;
        } else if (k == 3) {
            index = rnd() % n;
            keep = column[index];
            column[index] ^= 1u << (rnd() % 8);
        } else if (k == 4) {
            /* A one-symbol identity permutation on n>1 has many cycles.
             * Repeating the same endpoint cannot validate a short cycle. */
            memset(column, 0, n);
            for (unsigned j = 0; j < nr; ++j) rows[j] = 1;
        }
        int expected = p3_chain_inverse(NULL, 1, column, n, step, rows, nr, answer, scratch, b3);
        if (!k) assert(!expected && !memcmp(answer, text, n));
        if (k == 1 || (k == 4 && n > 1)) assert(expected == -1);
        for (unsigned variant = 0; variant < 2; ++variant) {
            method f = variant ? p4_pair_inverse : p4_chain_inverse;
            size_t size = variant ? b4 : b3;
            scratch[size] = 211;
            if (!k) {
                assert(f(crew, t, column, n, step, rows, nr, out + 1, scratch, size - 1) == -1);
                assert(f(crew, t, column, n, step, rows, nr, out + 1, scratch + 1, size) == -1);
            }
            const int alias = rnd() % 2;
            if (alias) memcpy(out + 1, column, n);
            int rc = f(crew, t, alias ? out + 1 : column, n, step, rows, nr, out + 1, scratch, size);
            assert(rc == expected && (rc || !memcmp(answer, out + 1, n)));
            assert(scratch[size] == 211 && out[0] == 217 && out[n+1] == 217);
            ++checks;
            refused += rc != 0;
        }
        if (k == 1 || k == 2) rows[index] = keep;
        if (k == 3) column[index] = (uint8_t)keep;
    }
    free(scratch); free(out); free(answer); free(column); free(text);
}

static void cap(kolmo_crew *crew) {
    const uint32_t n = 1u << 27, step = p3_row_step(n);
    uint32_t rows[64];
    size_t bytes = p4_pair_bytes(n, 16);
    uint8_t *block = malloc(n);
    uint8_t *scratch = malloc(bytes + 1);
    assert(block && scratch && bytes == (size_t)4 * n + 16 * 4 * 65792 + 786440);
    memset(block, 173, n);
    scratch[bytes] = 113;
    for (unsigned i = 0; i < 64; ++i) rows[i] = n - i * step;
    assert(!p4_pair_inverse(crew, 16, block, n, step, rows, 64, block, scratch, bytes));
    for (unsigned i = 0; i < n; ++i) assert(block[i] == 173);
    assert(scratch[bytes] == 113);
    free(scratch);
    free(block);
    puts("pair inverse at 128 MiB and exact T16 workspace passed");
}

int main(int argc, char **argv) {
    assert(!p4_pair_inverse(NULL, 1, NULL, 0, 1, NULL, 0, NULL, NULL, 0));
    assert(p4_pair_bytes(1, 0) == SIZE_MAX && p4_pair_bytes((1u<<27) + 1, 1) == SIZE_MAX);
    kolmo_crew *crew = kolmo_crew_create(16);
    assert(kolmo_crew_size(crew) == 16);
    for (unsigned n = 1; n <= 24; ++n)
        test(NULL, 1, n, 1u << (n % 6), n % 6);
    for (int t = 1; t <= 16; ++t) {
        unsigned step = 1u << (rnd() % 9 + 2);
        test(crew, t, 64 * step - 1, step, t % 6);
        test(crew, t, 64 * step + 1, step, (t + 2) % 6);
        test(crew, t, 64 * step, step, (t + 4) % 6);
    }
    /* 65,536 adjacent byte pairs plus the isolated wrap edge. */
    test(crew, 3, 131072, 1024, 6);
    test(NULL, 16, 131077, 1024, 0);
    test(crew, 7, 262145, 2048, 3);
    test(crew, 19, 262143, 2048, 5);
    if (argc > 1 && !strcmp(argv[1], "--large")) {
        test(crew, 4, (1u << 24) + 1, 1u << 19, 5);
        cap(crew);
    }
    kolmo_crew_destroy(crew);
    printf("inverse differential: %u comparisons, %u expected refusals, zero mismatches\n",
           checks, refused);
    return 0;
}
