#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Functions whose span (nm -n, up to the next symbol) covers a
# different number of 16 KiB pages in binary B than in binary A.
#   straddle.py A B
import subprocess,sys
PAGE=16384
def fns(b):
    out=subprocess.run(["nm","-n",b],capture_output=True,text=True).stdout.split("\n")
    s=[(int(p[0],16),p[2]) for p in (l.split() for l in out) if len(p)==3 and p[1] in "tT"]
    r={}
    for i,(a,n) in enumerate(s):
        z=s[i+1][0]-a if i+1<len(s) else 0
        r[n]=(a-0x100000000,z)
    return r
A,B=fns(sys.argv[1]),fns(sys.argv[2])
for n in A:
    if n not in B: continue
    a,z=A[n]; b,y=B[n]
    pa=(a+z-1)//PAGE-a//PAGE; pb=(b+y-1)//PAGE-b//PAGE
    if pa!=pb: print("%-28s %s: %#x+%d spans %d pages; %s: %#x+%d spans %d"%(n,sys.argv[1].split('/')[-1],a,z,pa+1,sys.argv[2].split('/')[-1],b,y,pb+1))
