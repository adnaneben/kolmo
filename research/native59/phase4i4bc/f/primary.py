"""Reconcile frozen primary records independently. Never construct panel inputs."""
# SPDX-License-Identifier: Apache-2.0
import argparse
import csv
from collections import Counter
from itertools import product
import hashlib
import json
from pathlib import Path
import re
from d2 import check, decode, reject_mutations

ROOT = Path(__file__).resolve().parent
P = ROOT.parent
ARMS = ("M","R","R0","N")
LEVELS = range(1,11)
TEAMS = (1,4,10)

def hexhash(s):
    return isinstance(s,str) and re.fullmatch(r"[0-9a-f]{64}", s) and s!="0"*64

def sha(b):
    return hashlib.sha256(b).hexdigest()

def unique(pairs):
    out = {}
    for k,v in pairs:
        check(k not in out, "duplicate field")
        out[k]=v
    return out

def read(path):
    return json.loads(path.read_bytes(),object_pairs_hook=unique)

def data(split):
    matrix=read(P/"matrix.json")
    recipes=read(P/"recipes.json")
    keys=[item["key"] for item in recipes if item["split"]==split]
    expected=39 if split=="dev" else 26
    check(len(keys)==len(set(keys))==expected==matrix["splits"][split],"family count")
    check(set(matrix["products"])==set(ARMS) and matrix["levels"]==list(LEVELS)
          and matrix["teams"]==list(TEAMS) and matrix["cap"]==1<<30,"matrix")
    check(matrix["matrixCells"][split]==expected*120,"matrix count")
    check(len({r["key"] for r in recipes})==len(recipes)==65, "overlap")
    check(Counter(item["category"] for item in recipes if item["split"]==split)
          == {k:expected//13 for k in range(1,14)}, "categories")
    check(all(re.fullmatch(r"[A-Za-z0-9_+.-]+",k) and k not in (".","..") for k in keys),"bad key")
    with (P/"evidence"/(split+".jsonl")).open() as f:
        rows=[json.loads(line,object_pairs_hook=unique) for line in f]
    by_key={r["key"]:r for r in recipes}
    for row in rows:
        check(row["key"] in by_key and all(row[f]==v for f,v in by_key[row["key"]].items()),"recipe")
    return keys,rows

def validate(split,keys,rows):
    wanted=set(product(keys,ARMS,LEVELS,TEAMS))
    seen={}
    for r in rows:
        k,arm,level,t=key=tuple(r[x] for x in ("key","arm","level","t"))
        check(key not in seen, "duplicate")
        check(key in wanted and type(level) is int and type(t) is int and r["split"]==split, "unknown")
        seen[key]=r
    check(wanted==set(seen),"coverage")
    hashes=set()
    for k in keys:
        source=seen[k,"M",1,1]["source"]
        n=seen[k,"M",1,1]["n"]
        check(hexhash(source) and type(n) is int and n>=0,"input")
        check(source not in hashes,"repeated source")
        hashes.add(source)
        for arm,level,t in product(ARMS,LEVELS,TEAMS):
            r=seen[k,arm,level,t]
            check(r["status"]=="ok","decline")
            check(r["n"]==n and r["source"]==r["restored"]==source and hexhash(r["wire"]),"digest")
            check(r["cap"]==2*n+4096 and r["memory"]==1<<30,"cap")
            check(type(r["size"]) is int and 28 <= r["size"] <= r["cap"],"charge")
            check(r["trace_equal"] is True and type(r["declared"]) is int
                  and 0 < r["declared"] <= r["memory"], "declaration")
            worker=r["workers"]
            check(worker is None or (type(worker) is int and 0<=worker<=t),"workers")
            fields=("size","wire","flags","route","declared")
            if r["route"]=="periodic":
                check(arm=="N" and level>=8 and 4096<=n<=2**20 and r["flags"]=="D2","route")
                check(worker==1 and r["declared"]==65536, "D2 owner")
            else:
                check(r["route"]=="stock" and r["flags"]!="D2","route")
                stock_flags(r)
                if arm=="N":
                    check(all(r[f]==seen[k,"M",level,t][f] for f in fields), "bypass")
            check(all(r[f]==seen[k,arm,level,1][f] for f in fields),"team")
    return seen

def summarise(keys, grid):
    answers=[]
    for arm,level in product(ARMS[:-1],LEVELS):
        stock=[grid[k,arm,level,1]["size"] for k in keys]
        test=[grid[k,"N",level,1]["size"] for k in keys]
        a,b=sum(stock),sum(test)
        increases={k:y-x for k,x,y in zip(keys,stock,test) if y>x}
        decreases={k:x-y for k,x,y in zip(keys,stock,test) if y<x}
        totals=[(100*(1-(b-y)/(a-x)),k) for k,x,y in zip(keys,stock,test)]
        prior,after={},{}
        if level>1:
            for k,x,y in zip(keys,stock,test):
                x0=grid[k,arm,level-1,1]["size"]
                y0=grid[k,"N",level-1,1]["size"]
                if x>x0:
                    prior[k]=x-x0
                if y>y0:
                    after[k]=y-y0
        routed=[i for i,k in enumerate(keys) if grid[k,"N",level,1]["route"]=="periodic"]
        over9=[i for i,k in enumerate(keys) if grid[k,"N",level,1]["category"]!=9]
        x=sum(stock[i] for i in routed)
        y=sum(test[i] for i in routed)
        other_s=sum(stock[i] for i in over9)
        other_n=sum(test[i] for i in over9)
        answers.append(dict(control=arm,level=level,stock=a,N=b,net=a-b,
                            wins=decreases,losses=increases,ties=len(keys)-len(decreases)-len(increases),
                            existing=prior,candidate=after,
                            routed_count=len(routed),routed_control=x,routed_candidate=y,
                            routed_share=x/a,other_net=(a-x)-(b-y),
                            share_needed_for_2pct_if_rest_tied=(0.02*x/(x-y) if x>y else None),
                            without_category_9=[other_s,other_n],
                            worsened={k:v-prior[k] for k,v in after.items()
                                      if k in prior and prior[k]<v},
                            new={k:v for k,v in after.items() if k not in prior},
                            size_2pct=(100*b<=98*a),leave_one_out_min=min(totals),
                            leave_one_out_max=max(totals)))
    return answers

def stock_flags(r):
    if r["flags"]=="-":
        check(r["n"]==0, "flag")
        return
    check(type(r["flags"]) is str, "flag")
    for token in r["flags"].split(","):
        check(re.fullmatch(r"[0-9]+/[0-9]+",token),"flag")
        codec,flag=map(int,token.split("/"))
        check(codec in BLOCK_CODES[r["arm"]] and flag < 15, "flag")
        if codec in (0,12,17,31,52,56):
            check(flag==0, "flag")

BLOCK_CODES={a:set() for a in ARMS}
with (P.parent/"phase4i/c/inventory/codecs.csv").open() as inventory:
    for entry in csv.DictReader(inventory):
        if "block" in entry["role"] and int(entry["id"]) not in (5,54,57,58):
            BLOCK_CODES[entry["baseline"]].add(int(entry["id"]))
BLOCK_CODES["N"]=BLOCK_CODES["M"]

def mutations(split,keys,rows):
    first=[row for row in rows if row["arm"]=="M" and row["level"]==1 and row["t"]==1]
    base=next(row for row in first if row["n"]>0)
    variants=[
        ("unknown",dict(base,arm="other")),
        ("route",dict(base,route="periodic")),
        ("flag",dict(base,flags="255/16")),
        ("decline",dict(base,status="declined",size=1)),
        ("digest",dict(base,restored="0"*64)),
        ("team",dict(base,wire="1"*64)),
        ("cap",dict(base,memory=2**30-1)),
        ("charge",dict(base,size=0)),
        ("workers",dict(base,workers=2))]
    bad=[("duplicate",rows+[base]),("coverage",rows[:-1])]
    for error,fake in variants:
        bad.append((error,[fake if row is base else row for row in rows]))
    for error,record in bad:
        try:
            validate(split,keys,record)
        except ValueError as e:
            check(str(e)==error, f"wrong rejection {error} -> {e}")
        else:
            raise AssertionError(error)
    try:
        json.loads('{"size":1,"size":2}',object_pairs_hook=unique)
    except ValueError as e:
        check(str(e)=="duplicate field","duplicate field")
    else:
        raise AssertionError("duplicate field")
    return len(bad)+1

def check_d2(wire, grid):
    inverse=[]
    tests=0
    for (k,a,l,t),row in sorted(grid.items()):
        if row["route"]!="periodic":
            continue
        frame=(wire/f"{k}-{l}-{t}.d2").read_bytes()
        check(row["wire"]==sha(frame) and len(frame)==row["size"],"custom frame")
        raw=decode(frame,row["n"],l)
        check(sha(raw)==row["source"],"independent inverse")
        if t==1:
            tests+=reject_mutations(frame,len(raw),l)
        inverse.append([k,l,t,len(frame),sha(frame),sha(raw)])
    return {"inverse":inverse,"rejections":tests}

def run(split,wire,save):
    keys,rows=data(split)
    grid=validate(split,keys,rows)
    scores=summarise(keys,grid)
    if split=="dev":
        selected=[r for r in rows if r["route"]=="periodic"]
        check(len(selected)==9 and {r["key"] for r in selected}=={"cadence"}, "initial route scope")
        # Model ledger [eligible, paid8, paid9, paidU, probe] from the primary driver.
        for r in selected:
            check(len(r["model"])==5 and r["model"][r["level"]-7]==r["size"],
                  "model versus charged bytes")
        u=grid["cadence","N",10,1]
        check(8 * grid["cadence","M",10,1]["size"] < u["model"][4], "U veto")
        check(not any(r["size_2pct"] for r in scores), "initial size decision")
    report={"split":split,"cells":len(rows),"families":len(keys),
            "matrix_mutations":mutations(split,keys,rows),"effects":scores}
    if wire is not None:
        report.update(check_d2(wire,grid))
    path=ROOT/(split+".json")
    if save:
        check(wire is not None,"wire required")
        with path.open("x") as f:
            json.dump(report,f,indent=1)
            f.write("\n")
    check(path.is_file(),"missing independent record")
    if path.exists():
        prior=read(path)
        ink=prior.pop("inverse")
        bad=prior.pop("rejections")
        expected=[[k,l,t,r["size"],r["wire"],r["source"]]
                  for (k,a,l,t),r in sorted(grid.items()) if r["route"]=="periodic"]
        check(ink==expected and bad==10*sum(t==1 for k,l,t,z,w,s in ink),"D2 join")
        if wire is not None:
            check(report.pop("inverse")==ink and report.pop("rejections")==bad,"D2 replay")
        check(json.loads(json.dumps(report))==prior,"summary mismatch")
        print("F independent D2 receipts",len(ink),"mutations",bad)
    print("F primary",split,len(grid),"invalid matrices rejected",report["matrix_mutations"])
    for r in scores:
        if r["level"] in (8,9,10):
            print(r["control"],r["level"],"stock",r["stock"],"N",r["N"],"lost",r["losses"],
                  "added inversions",r["new"],"LOO min",r["leave_one_out_min"])

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--split",choices=("dev","fresh"),default="dev")
    p.add_argument("--wire",type=Path)
    p.add_argument("--save",action="store_true")
    args=p.parse_args()
    run(args.split,args.wire,args.save)
