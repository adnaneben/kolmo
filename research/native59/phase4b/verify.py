"""Offline checks for the Phase 4B development evidence. No timing or build."""
import csv
from pathlib import Path

root = Path(__file__).resolve().parent
def require(ok, subject):
    if not ok:
        raise ValueError(subject)
def table(path):
    with (root / path).open() as f:
        return list(csv.DictReader(f))
rows=table("evidence/final.csv")
require(len(rows)==len({r["name"] for r in rows})==18, "panel coverage")
for k in (1,2,3):
    old=table(f"evidence/attempt{k}.csv")
    require(len(old)==len(rows),"ablation coverage")
    for before,after in zip(old,rows):
        # The static branch was corrected after the first failed replay.
        for field,v in before.items():
            if k==1 and field.startswith("auto"):
                continue
            require(v==after[field], (field,k,before["name"]))
for r in rows:
    n=int(r["n"])
    require(r["verified"]=="1" and int(r["c18"])==(n if int(r["c18_rc"])<0 else min(n,int(r["c18_rc"]))),r["name"])
    for policy in ["small","large","auto","copy","predict","mean"]:
        slots=(n+(1<<20)-1)//(1<<20) if policy=="small" else (n+(1<<22)-1)//(1<<22)
        frame=int(r[policy+"_frame"])
        require(len(r[policy+"_mode"])==slots and 16+8*slots<=frame<=16+8*slots+n and int(r[policy])==min(n,frame),policy)
    require(r["predict_hash"]==r["mean_hash"],"mean comparison")
vectors=(root.parents[2]/"tests/independence/vectors/v1.txt").read_text()
five=table("evidence/five.csv")
require(len(five)==10,"reference count")
for name in ["runs:1048577:16","skew:3000000:20"]:
    x=next(r for r in rows if r["name"]==name)
    refs=[r for r in five if r["name"]==name]
    require([r["case"] for r in refs]==list("01234"),name)
    for r in refs:
        require(r["input_fnv"]==x["fnv"] and r["restored"]=="1",name)
        require(f"input {name} n={x['n']} fnv={x['fnv']}" in vectors,name)
        expected=f"c18 {name} set={r['case']} rc={r['bytes']} fnv={r['encoded_fnv']}"
        require(expected in vectors,name)
    print(name, "best reference",min(int(r["bytes"]) for r in refs),"candidate",x["predict_frame"])
# Added 2026-12-16 (review note B153-4): the README headline (all nine repository
# files larger than codec 18, +6.12% in total) is now checked, not only printed.
headline={"repository":(1396070,1315596,"+6.12%",(0,9,0))}
for group in ("synthetic","repository","archive"):
    panel=[r for r in rows if r["panel"]==group]
    default=sum(int(r["c18"]) for r in panel)
    pred=sum(int(r["predict"]) for r in panel)
    deltas=[int(r["predict"])-int(r["c18"]) for r in panel]
    wlt=(sum(x<0 for x in deltas),sum(x>0 for x in deltas),deltas.count(0))
    print(group,pred,default,f"{100*(pred/default-1):+.2f}%", "W/L/T",*wlt)
    if group in headline:
        require(headline[group]==(pred,default,f"{100*(pred/default-1):+.2f}%",wlt),("headline",group))
for f,count in [("max-only",38),("ultra-only",16)]:
    trials=table("routes/"+f+".csv")
    require(len(trials)==count,f)
    for r in trials:
        require(r["stock_decode"]==r["thread_equal"]=="1",r["name"])
        delta=int(r["trial_B"])-int(r["stock_B"])
        require(delta==int(r["delta"]),r["name"])
        if f=="ultra-only" or r["kind"]!="gif" or r["level"]!="-Ue":
            require(delta==0,r["name"])
        if f=="ultra-only" and r["level"]=="-Ue" and r["cap"]=="auto":
            price9=next(x["trial_B"] for x in trials if x["name"]==r["name"] and x["level"]=="-9e")
            require(int(r["trial_B"])<=int(price9),r["name"])
    print(f,len(trials),"checked rows")
require(sum(int(r["team_checks"]) for r in table("evidence/final-threads.csv"))==154,"thread checks")
previous=table("evidence/heap-agnostic.csv")
planned=table("evidence/heap-planned.csv")
require(len(planned)==len(previous)==154,"heap cases")
for old,new in zip(previous,planned):
    for key in ("input","policy","encode_threads","decode_threads","decode_bound"):
        require(old[key]==new[key],key)
    for run in (old,new):
        for op in ("encode","decode"):
            require(0<=int(run[op+"_peak"])<=int(run[op+"_bound"]),run["input"])
    require(int(new["encode_bound"])<=int(old["encode_bound"]),new["input"])
print("Evidence verified")
