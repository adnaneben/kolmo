/* SPDX-License-Identifier: Apache-2.0
 * Standalone guard-size test. One supplied byte string, no codec invocation. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "gate.h"
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    size_t n = strtoul(argv[1],NULL,10);
    if (n > 1048576) return 2;
    uint8_t *s = malloc(n ? n : 1);
    if (!s || fread(s,1,n,stdin)!=n || fgetc(stdin)!=EOF) {
        free(s);
        return 3;
    }
    d_counts c={0,0,0};
    int use=d_choose8(s,n,&c);
    printf("%u %u %u %d\n",c.ascii,c.short_hits,c.long_hits,use);
    free(s);
    return 0;
}
