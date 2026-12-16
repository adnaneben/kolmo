"""TC header, arithmetic, resource, alias and malformed checks. No main-panel inputs."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import json
from collections import Counter
from pathlib import Path
import runpy, sys
from inverse import fixture, read, Invalid, require
from probes import PLAN, ROOT, probes

def sha(b):
    return hashlib.sha256(b).hexdigest()

def expected():
    for raw in probes():
        n = len(raw)
        for m in PLAN["modes"]:
            wire = fixture(raw, m)
            z = len(wire)
            for op, action in enumerate(PLAN["tc_enc"]+PLAN["tc_dec"]):
                task = "pack" if op < 5 else "read"
                source = raw if task == "pack" else wire
                limit = ((4*n+4096 if op == 0 else z-(op==2))
                         if task == "pack" else n-(op==10))
                if op == 7:
                    source += b"\0"
                elif op == 8:
                    source = source[:-1]
                elif op == 9:
                    source = b"\xff" + source[1:]
                elif op == 11:
                    source = source[:1] + bytes([source[1]^128]) + source[2:]
                elif op == 12:
                    source = source[:-1] + bytes([source[-1]^1])
                try:
                    if task == "pack":
                        value = wire if op not in (2,3) else None
                    elif op == 6:
                        value = None
                    else:
                        value = read(source, limit)
                except Invalid:
                    value = None
                outcome = "refused"
                if value is not None:
                    outcome = ("valid" if task=="pack" or op==5 else
                               "alias_same" if value==raw else "alias_other")
                require(op != 5 or value==raw, "wrong inverse")
                require(op not in (7,8,9) or value is None, "framing")
                yield dict(n=n, mode=m, index=op, direction=task, case=action,
                           length=len(source), capacity=limit, source=sha(source),
                           predicted=outcome, expected=sha(value) if value is not None else None), value

def frame_receipts(trial):
    with (trial/"frame.log").open("rb") as fh:
        while line:=fh.readline():
            n,m,op,length,cap,size,code,k,h,t=map(int,line.split())
            size = size if op < 5 else (0 if code else cap)
            payload=fh.read(size)
            require(len(payload)==size, "truncated scratch")
            yield dict(n=n, mode=m, index=op,length=length,capacity=cap,
                       size=size,rc=code if op>=5 else None,
                       result=sha(payload) if size else None,requests=k,asked=h,changed=t)

def vector_receipts(path):
    with path.open() as file:
        for line in file:
            row=json.loads(line)
            w=bytes.fromhex(row.pop("wire"))
            count=row["n"]
            require(w[0]==208+row["mode"],"mode")
            recovered=read(w,count)
            yield dict(row,size=len(w),payload=sha(w),
                       inverse=sha(recovered),recode=sha(fixture(recovered,row["mode"])))

def filehash(path):
    return sha(path.read_bytes())

def sources():
    return {k:filehash(ROOT/k) for k in [
        "plan.json","probes.py","probe.sh","probe.c","inverse.py",
        "../b/tc.c","../b/tc.h","../b/WIRE.md"]}

def record(trial,vpath,where):
    require(not (trial/"stderr").read_bytes(),"sanitizer log")
    for name, entries in [("tc.jsonl",frame_receipts(trial)),
                          ("vectors.jsonl",vector_receipts(vpath))]:
        with (where/name).open("x") as f:
            for row in entries:
                f.write(json.dumps(row,separators=(",",":"),sort_keys=True)+"\n")
    meta=dict(sources=sources(),counters={"model":789664},artifacts={
        **{k:filehash(trial/k) for k in ("tc.o","test","stderr","frame.log","raw")},
        "B-vectors":filehash(vpath)},toolchain=(trial/"toolchain").read_text().splitlines(),
        records={k:filehash(where/k) for k in ("tc.jsonl","vectors.jsonl")})
    (where/"build.json").write_text(json.dumps(meta,indent=2,sort_keys=True)+"\n")

def verify(where):
    meta=json.loads((where/"build.json").read_text())
    require(meta["sources"]==sources(), "source digest")
    require(meta["artifacts"]["stderr"]==sha(b""), "sanitizer check")
    require(meta["artifacts"]["raw"]==sha(b"".join(probes())), "generated inputs")
    def lines(name):
        require(meta["records"][name]==filehash(where/name),"ledger digest")
        return [json.loads(line) for line in (where/name).read_text().splitlines()]
    rows=lines("tc.jsonl")
    require(len(rows)==PLAN["caps"]["tc_calls"], "receipt count")
    totals,dirty=Counter(),Counter()
    aliases=[]
    for (r,v),actual in zip(expected(), rows, strict=True):
        for k in ("n","mode","index","length","capacity"):
            require(actual[k]==r[k],"shape")
        require(actual["result"]==r["expected"] and actual["size"]==(len(v) if v else 0),
                f"reader or writer disagrees {r}")
        i=r["index"]
        require(actual["rc"]==(None if i<5 else (0 if v else -1)), "return code")
        k=int(i!=9 and r["capacity"]>0)
        require(actual["requests"]==k and actual["asked"]==k*meta["counters"]["model"],"requests")
        require(0<=actual["changed"]<=actual["capacity"], "changed range")
        if i in (3,6) or not k:
            require(actual["changed"]==0, "unadmitted write")
        totals[r["predicted"]]+=1
        if r["predicted"].startswith("alias"):
            aliases.append((r["n"],r["mode"],r["case"]))
        if not v and actual["changed"]:
            dirty[r["case"]]+=1
    vec=lines("vectors.jsonl")
    ids={(a["id"],a["group"],a["mode"]) for a in vec}
    require(len(ids)==len(vec)==64 and sum(a["group"]=="panel" for a in vec)==48,"vector count")
    b=runpy.run_path(str(ROOT.parent/"b"/"data.py"))
    files={group:dict(b[key]()) for group,key in [("tiny","tiny"),("panel","cases")]}
    require(ids=={(key,group,mode) for group in files for key in files[group]
                  for mode in ([1] if group=="tiny" else [0,1])}, "B keys")
    for a in vec:
        source=files[a["group"]][a["id"]]
        payload=fixture(source,a["mode"])
        require(len(source)==a["n"] and len(payload)==a["size"] and
                a["inverse"]==a["raw"]==sha(source) and
                a["recode"]==a["payload"]==sha(payload),"B receipt")
    require(len(vec)+len(rows)<=PLAN["caps"]["jobs"],"budget")
    print("F independent TC checks",dict(totals),len(vec),"extra B vectors")
    print("Aliases",aliases)
    print("Refusals with visible changes",dict(dirty))
    return vec

if __name__=="__main__":
    if len(sys.argv)==4:
        record(*(Path(a) for a in sys.argv[1:]))
        verify(Path(sys.argv[3]))
    else:
        require(len(sys.argv)==1,"usage")
        verify(ROOT)
