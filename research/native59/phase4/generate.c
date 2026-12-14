/* SPDX-License-Identifier: Apache-2.0 */
#include "indep.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv) {
    if(argc!=3) return 1;
    int n;
    uint8_t *p=indep_make_input(argv[1],&n);
    if(!p || n<=0 || indep_fnv(p,n)!=strtoull(argv[2],NULL,16)) return 1;
    size_t k=fwrite(p,1,(size_t)n,stdout);
    free(p);
    return k!=(size_t)n;
}
