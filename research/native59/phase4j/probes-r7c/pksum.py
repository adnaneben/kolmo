#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Summary of peaks.py rows: per binary against REF, the
# per-cell (file, policy) change of the max over runs of ru_maxrss and footprint, the count of cells 16 KiB or more
# above REF, and the preset maxima (max over files per policy) of ru_maxrss and footprint.
#   pksum.py PEAKS.tsv REF_BIN_NAME
import sys, collections
# max over runs per (file,pol,bin); compare bins vs first bin
rows=[l.rstrip("\n").split("\t") for l in open(sys.argv[1])]
ref=sys.argv[2]
mx=collections.defaultdict(lambda:[0,0])
for f,p,side,t,b,k,rss,fp in rows:
    m=mx[(f,p,b)]; m[0]=max(m[0],int(rss)); m[1]=max(m[1],int(fp))
bins=sorted({k[2] for k in mx})
keys=sorted({(k[0],k[1]) for k in mx})
for b in bins:
    if b==ref: continue
    d=[(mx[(f,p,b)][0]-mx[(f,p,ref)][0], mx[(f,p,b)][1]-mx[(f,p,ref)][1], f,p) for f,p in keys if (f,p,b) in mx and (f,p,ref) in mx]
    pos=[x for x in d if x[0]>=16384]
    print(b,"vs",ref,"cells",len(d),"rss KiB min/max",min(x[0] for x in d)//1024,max(x[0] for x in d)//1024,
          "fp KiB min/max",min(x[1] for x in d)//1024,max(x[1] for x in d)//1024,"rss>=+16KiB:",len(pos))
    # per policy max of peak over files (preset maxima)
    for p in sorted({k[1] for k in keys},key=int):
        a=max(mx[(f,p,b)][0] for f,q in keys if q==p and (f,p,b) in mx); r=max(mx[(f,p,ref)][0] for f,q in keys if q==p and (f,p,ref) in mx)
        print("   p%s preset max rss %d -> %d KiB (%+d)"%(p,r//1024,a//1024,(a-r)//1024))
print("footprint preset maxima (KiB):")
for b in bins:
    print(" ", b, " ".join("p%s %d"%(p, max(mx[(f,p,b)][1] for f,q in keys if q==p and (f,p,b) in mx)//1024) for p in sorted({k[1] for k in keys},key=int)))
