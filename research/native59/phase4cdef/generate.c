/* SPDX-License-Identifier: Apache-2.0 */
#include "indep.h"
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
int main(int argc,char **argv) {
    int n;
    if(argc!=2) return 2;
    uint8_t *p=indep_make_input(argv[1],&n);
    if(!p || n<0 || fwrite(p,1,(size_t)n,stdout)!=(size_t)n) return 1;
    free(p);
    return 0;
}
