/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-23 (lane SF): test only. Prints b4_inverse_heap(n, threads) for threads 1-4 at several n
 * (lanes/SF.md section 1; log logs/inverse_heap.log). From this directory:
 *   cc -O2 -I.. -I../model -I../../../../src ih.c ../inverse.c ../../../../src/algo/par.c -lpthread -o ih */
#include <stdio.h>
#include <stddef.h>
size_t b4_inverse_heap(int,int);
int main(void) {
    int ns[]={1<<20,(2<<20)-1,2<<20,3<<20,4<<20,8<<20,(16<<20)-1,16<<20,24<<20,32<<20,48<<20,64<<20,96<<20,128<<20};
    for(unsigned i=0;i<sizeof ns/sizeof *ns;i++) {
        printf("%10d %6.2fMiB:",ns[i],ns[i]/1048576.0);
        for(int t=1;t<=4;t++) printf(" t%d=%zu(%.3f)",t,b4_inverse_heap(ns[i],t),b4_inverse_heap(ns[i],t)/1048576.0);
        printf("\n");
    }
    return 0;
}
