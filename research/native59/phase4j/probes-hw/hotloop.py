#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): probe only, new file, not Codex code. Static loop counts of an otool disassembly.
import sys,re
# hotloop.py DEC_FAST.s : for each umulh, the innermost loop around it (a later branch back to an address before it,
# nearest such), with static counts: instructions, stack accesses, movs; and whether the coder is in memory.
L=[]
for l in open(sys.argv[1]):
    w=l.rstrip('\n').split('\t')
    if len(w)<2: continue
    try: a=int(w[0],16)
    except: continue
    L.append((a,w[1],'\t'.join(w[2:])))
for i,(a,op,arg) in enumerate(L):
    if op!='umulh': continue
    best=None
    for j in range(i+1,len(L)):
        b,op2,arg2=L[j]
        m=re.match(r'0x([0-9a-f]+)',arg2.split(',')[-1].strip())
        if op2 in('b','b.hs','b.lo','b.hi','b.ls','cbz','cbnz','b.ne','b.eq') and m:
            t=int(m.group(1),16)
            if t<a and (best is None or t>best[0]): best=(t,b)
        if j-i>400: break
    if not best: continue
    s,e=best
    body=[x for x in L if s<=x[0]<=e]
    st=sum('[sp' in x[2] for x in body); mv=sum(x[1].startswith('mov') for x in body)
    mem='[x19, #0x10]' in L[i+1][2]
    print(f"umulh@{a:x} loop {s:x}-{e:x}: instr {len(body)} stack {st} mov {mv} coder_in_memory={mem}")
