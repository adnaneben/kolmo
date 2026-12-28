// SPDX-License-Identifier: Apache-2.0
/* CLAUDE 2026-12-25 (lane DW): new file, test only. Prints the one-thread walk's ACTUAL heap, mw_size(n, count).bytes,
 * for the n and counts on the command line (b4_inverse_heap(n, 1) is its bound over the counts). Built twice, with
 * this tree's inverse.c and with the base's (INV_SRC), so that the two outputs can be compared per (n, count):
 *   cc -DINV_SRC='"path/inverse.c"' ... mwsize.c sort.c par.c;  mwsize N [N...]   (counts 1..RULE_ROWS) */
#ifndef INV_SRC
#define INV_SRC "../inverse.c"
#endif
#include INV_SRC
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        const int n = atoi(argv[i]);
        for (int c = 1; c <= RULE_ROWS; c++) {
            const int step = (n + c - 1) / c, count = 1 + (n - 1) / step;
            if (count != c) continue;
            printf("n %d count %d bytes %zu bound %zu\n", n, c, mw_size(n, c).bytes, b4_inverse_heap(n, 1));
        }
    }
    return 0;
}
