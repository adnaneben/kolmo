# SPDX-License-Identifier: Apache-2.0
"""Counters in standalone instrumentation builds. No clocks."""
from pathlib import Path
import sys

src = Path(sys.argv[1]).read_text()
def insert(anchor, snippet):
    global src
    if src.count(anchor) != 1:
        raise ValueError(anchor)
    src = src.replace(anchor, anchor + snippet)

insert('#include <string.h>', r'''
#include <stdio.h>
static unsigned long long hashes, features, terms, steps, clears, fresh, bits, observes;
''')
insert('static uint32_t scatter(uint32_t x) {', ' ++hashes;')
insert('feature[j] = learner->power[c[1]] - learner->power[c[0]];', ' ++features;')
insert('dot += (a[j] + b[j]) * feature[j];', '')
# Keep both braced and unbraced loops single statements.
src = src.replace('dot += (a[j] + b[j]) * feature[j];',
                  '{ ++terms; dot += (a[j] + b[j]) * feature[j]; }')
insert('int step = feature[j] * error;', ' ++steps;')
insert('if (tag != p->tag) {', ' ++clears;')
insert('page[j] = p;', ' fresh += !(p->count[0][0] | p->count[0][1]);')
insert('unsigned p1 = 32768;', ' ++bits;')
insert('static void observe(uint8_t *pair, unsigned bit) {', ' ++observes;')
insert('if (!work) return -1;', '''
        hashes = features = terms = steps = clears = fresh = bits = observes = 0;
''')
insert('if (read != payload) return -1;', r'''
        fprintf(stderr, "%zu %llu %llu %llu %llu %llu %llu %llu %llu\n",
                scratch(slots(n), variant), hashes, features, terms, steps, clears, fresh, bits, observes);
''')
print(src, end='')
