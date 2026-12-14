/* SPDX-License-Identifier: Apache-2.0 */
#include "frame.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Give T10 ten schedulable jobs, a short last block and both changed paths. */
int main(int argc, char **argv) {
    assert(argc == 2);
    int threads = atoi(argv[1]);
    const size_t block = 1u << 22, n = block*9 + 65539;
    uint8_t *in = malloc(n), *out = malloc(n), *frame = malloc(b4_bound(n));
    assert(in && out && frame);
    for (size_t i = 0; i < n; ++i) {
        size_t k = i / block, j = i % block;
        in[i] = (uint8_t)((k & 1) ? (j % (67+k))*113 : (j+j/13+k));
    }
    size_t z = b4_pack(in, n, frame, b4_bound(n), B4_PREDICT, threads);
    assert(z > 96);
    for (unsigned i = 0; i < 10; ++i) {
        int mode = frame[19+i*8];
        assert((i & 1) ? (mode == COPIED || mode == COPIED_COLUMN) : mode == DELTA);
    }
    assert(!b4_unpack(frame, z, out, n, threads) && !memcmp(out, in, n));
    /* Stream both sides to the SHA-256 checker without raw files on disk. */
    if (fwrite(in, 1, n, stdout) != n || fwrite(out, 1, n, stdout) != n ||
        fwrite(frame, 1, z, stdout) != z || fflush(stdout)) return 1;
    free(frame);
    free(out);
    free(in);
    return 0;
}
