#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): probe only, new file, not Codex code. Static loop counts of an otool disassembly.
import sys,re
# loopstat.py FILE.s START END : static counts of the address range [START, END]
f,s,e=sys.argv[1],int(sys.argv[2],16),int(sys.argv[3],16)
n=st=mv=0
for l in open(f):
    w=l.split('\t')
    if len(w)<2: continue
    try: a=int(w[0],16)
    except: continue
    if s<=a<=e:
        n+=1
        if '[sp' in l: st+=1
        if w[1].startswith('mov'): mv+=1
print(f"instr {n} stack {st} mov {mv}")
