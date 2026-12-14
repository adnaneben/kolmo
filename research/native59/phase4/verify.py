#!/usr/bin/env python3
"""Check frozen aggregate evidence and individual frame provenance, offline."""
import csv
from pathlib import Path

root = Path(__file__).resolve().parent
def check(ok, key):
    if not ok:
        raise ValueError(key)

def table(name):
    with (root / name).open() as f:
        return list(csv.DictReader(f,delimiter='\t'))

def panel(name):
    out={}
    for r in table('evidence/'+name+'.tsv'):
        key=(r['subset'],r['input'],r['variant'])
        check(key not in out,key)
        n,old,ref,frame,price = [int(r[f]) for f in ('bytes','p3_frame','c18','n4_frame','price')]
        check(24<=frame<=n+24 and price==min(frame,n),key)
        check(price-min(n,old)==int(r['delta_p3']) and price-ref==int(r['delta_c18']),key)
        check(len(bytes.fromhex(r['frame_sha256']))==len(bytes.fromhex(r['sha256']))==32,key)
        out[key]=r
    return out

sparse,control,guarded,best = map(panel,['integrated','control','guarded','compete'])
check(len(best)==60 and len(sparse)==69 and sparse.keys()==control.keys()==guarded.keys(), 'coverage')
totals={}
for (group,name,v),row in best.items():
    check(v=='compare',v)
    k=(group,name,'adaptive')
    pair=[guarded[k],sparse[k]]
    for candidate in pair+[control[k]]:
        for field in ('sha256','bytes','c18','p3_frame'):
            check(candidate[field]==row[field],(k,field))
    winner=min(pair,key=lambda r:int(r['n4_frame']))
    check(winner['frame_sha256']==row['frame_sha256'] and winner['n4_frame']==row['n4_frame'],k)
    old=min(int(row['bytes']),int(row['p3_frame']))
    check(int(guarded[k]['price'])<=old and int(row['price'])<=old,k)
    values=[old,int(row['c18']),int(sparse[k]['price']),int(control[k]['price']),
            int(guarded[k]['price']),int(row['price'])]
    totals[group]=[x+y for x,y in zip(totals.get(group,[0]*6),values)]
check(totals=={
    'dev30':[496895,517254,499942,497386,496895,496872],
    'scale9':[2412663,2723202,2457528,2413160,2412663,2409007],
    'transfer12':[298061,292779,320594,298061,298061,296198],
    'model9':[4994265,4273136,4286501,4529111,4529111,4286501]},totals)
timing=table('evidence/window1.tsv')
check(len(timing)==188 and sum(r['flag']=='noise' for r in timing)==1,'window 1 flags')
sizes=table("evidence/finalarena.tsv")+table("evidence/comparearena.tsv")
mib=1<<20
check([r["variant"] for r in sizes]==["plain","sampled","compare"],"arena coverage")
for r in sizes:
    v=r["variant"]
    n=int(r["input_B"])
    enc=686*mib+(n+24 if v=="compare" else 0)
    dec=560*mib+(17*1024 if v=="sampled" else 0)
    check(n==128*mib and int(r["enc_arena_B"])==enc and int(r["dec_arena_B"])==dec,v)
    check(int(r["enc_live_B"])==enc+2*n+24 and int(r["dec_live_B"])==dec+3*n+24,v)
    check(r["short_arenas_refused"]==r["exact_roundtrip"]=="1",v)
    if v!="compare":
        check(r["relocation"]=="1" and int(r["verified_literal_B"])==117374976,v)
with (root/"evidence/admission.csv").open() as f:
    admissions=list(csv.DictReader(f))
seen=set()
for item in admissions:
    r={k:int(v) for k,v in item.items()}
    n=r["input_B"]
    key=(n,r["policy"],r["encode_slots"],r["decode_slots"])
    check(key not in seen,key)
    seen.add(key)
    for mode,slots in (("enc","encode_slots"),("dec","decode_slots")):
        charge=(2*n+24+r[mode+"_arena_B"]+7)//8*8
        check(charge*r[slots]==r[mode+"_live_B"],key)
    check(r["declared_B"]>=r["dec_live_B"] and
          r["cap_B"]==max(r["declared_B"],r["enc_live_B"]),key)
check(len(seen)==297,"admission coverage")
print("Exact 128 MiB checks for plain, sampled and compare, 297 budget cases")
for group,values in totals.items(): print(group,*values)
print('267 comparisons, 60 exact selected hashes, 188 historical paired medians')
