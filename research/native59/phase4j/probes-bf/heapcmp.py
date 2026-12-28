#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file, test only. Lane BF adds no heap (the counts live on the stack), so its heap
# proof is that every peak of trial_heap.c (build.sh heap: every policy, generated inputs, the two-block inputs at 1, 2
# and 4 encode threads and 1-4 decode threads) equals the base's: line by line, the same case and the same peak= values.
# Base: trial_heap.c built from claude/p4j-r7c's tree with build.sh's flags (logs/heapcmp-trial_heap-r7c.log); this
# tree: build/p4j/trial_heap.log from `build.sh heap` (logs/heapcmp-trial_heap-bf.log). Output: logs/heapcmp.txt.
#   heapcmp.py BASE.log NEW.log
import re, sys
def peaks(fn):
    out = []
    for l in open(fn):
        m = re.findall(r'(\w*peak)=(\d+)', l)
        if m: out.append((re.sub(r'(\w*peak|slack|bound)=\S+', '', l).strip(), tuple(m)))
    return out
a, b = peaks(sys.argv[1]), peaks(sys.argv[2])
print(len(a), len(b))
diff = [(x, y) for x, y in zip(a, b) if x != y]
print("same", sum(1 for x, y in zip(a, b) if x == y), "diff", len(diff))
for x, y in diff: print(x, "\n ", y)
print("encoder peaks differing:", sum(1 for x, y in diff if any(k != "dec_peak" for k, _ in x[1] + y[1])))
