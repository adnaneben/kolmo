"""Independent recomputation of A's complete automatic -8 and adjacent totals."""
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
from itertools import product
import json

def expect(ok):
    if not ok:
        raise ValueError("A image receipt")

def review():
    path = Path(__file__).resolve().parent.parent/"a"/"rows.jsonl"
    rows = [json.loads(r) for r in path.read_text().splitlines()]
    keys = [f"{a}-{b}" for a,b in product(
        ("screen","ripple","noise","bands","contour","speckle"),(1,3))]
    wanted = (set(product(keys,("M","R"),(7,),[1]))
              | set(product(keys,("M","R","R0","A1","A2","Z14"),(8,9,10),[1]))
              | set(product(keys,("S1","S2","A1","A2","Z14"),[0],[1]))
              | set(product(("bands-1","speckle-3"),("M","A1","A2","Z14"),[8],(4,10))))
    group = {(r["key"],r["role"],r["level"],r["team"]):r for r in rows}
    expect(len(rows)==len(group)==316 and set(group)==wanted)
    for (k,a,l,t),r in group.items():
        expect(r["source"]==r["restored"]==group[k,"M",8,1]["source"])
        expect(r["wire"]==group[k,a,l,1]["wire"] and r["short"]<0 and 0<r["declared"]<=2**30)
        if l==0 and a.startswith("A"):
            expect(r["wire"]==group[k,"S"+a[-1],0,t]["wire"])
        if r["private"]:
            expect(a[-1] in ("1","2") and r["codec"]==12 and r["ops"]==[6])
            expect(r["leaves"][0][0]==int(a[-1]))
            expect(r["graph"]==group[k,a,0,1]["graph"])
            expect(r["bytes"]==group[k,a,0,1]["bytes"])
            if l:
                expect(len(r["offer"])==1 and r["offer"][0]["size"]+52==r["bytes"])
    def z(k,role,l):
        return group[k,role,l,1]["bytes"]
    for l in (8,9,10):
        base=sum(z(k,"M",l) for k in keys)
        optimistic=sum(min(z(k,a,l) for a in ("M","Z14","A1","A2")) for k in keys)
        print(l, "T1 M",base,"hindsight saving including M",base-optimistic)
        for a in ("A1","A2"):
            paid=sum(z(k,a,l) for k in keys)
            selected=[k for k in keys if group[k,a,l,1]["private"]]
            delta={b:paid-sum(z(k,b,l) for k in keys) for b in ("M","R","R0","Z14")}
            growth={k:z(k,a,l)-z(k,"M",l) for k in keys if z(k,a,l)>z(k,"M",l)}
            wins=[k for k in selected if all(200*z(k,a,l)<=199*z(k,b,l) for b in ("M","R"))]
            inverted=[k for k in keys if z(k,a,l)>z(k,"M" if l==8 else a,l-1)
                       and z(k,"M",l)<=z(k,"M",l-1)]
            print(a,"delta",delta,"growth",growth,"new inversions",inverted,"selected wins",wins)
            expect(not (all(x<0 for x in delta.values()) and wins and not growth and not inverted))

if __name__=="__main__":
    review()
