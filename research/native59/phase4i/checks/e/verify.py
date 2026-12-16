"""Offline audit. No encodes, no transfer or stock binaries needed."""
# SPDX-License-Identifier: Apache-2.0
from collections import Counter
from pathlib import Path
import json
import re
import sys
import csv
import io
from cases import CLIPS, HERE, manifest
from stock import PINS, control, fmt


def each(d, name):
    rows = [json.loads(line) for line in (d/name).read_text().splitlines()]
    assert len(set(r["id"] for r in rows))==len(rows)
    return {r["id"]:r for r in rows}


def hashok(x):
    return re.fullmatch("[a-f0-9]{64}",x)


def layout(q,n,z):
    assert sum(q["costs"].values())==z and q["total_bits"]==8*z
    items = q["blocks"]
    assert sum(b["raw"] for b in items)==n
    assert 32+sum(16+b["comp"] for b in items)==z
    assert q["route"]==",".join(f'{control.NAMES[b["codec"]]}/t{b["tflag"]}' for b in items)
    for b in items:
        assert sum(b["costs"].values())==b["coded_bytes"]
        assert b["coded_offset"]+b["coded_bytes"]<=z
        assert b["comp"]>=b["coded_bytes"]+4
    return items


def stock_row(m,r):
    z = r["size"]
    assert r["id"]==m["id"] and 0<z<=m["cap"]
    assert r["restored"]==m["source"] and hashok(r["wire"])
    assert r["parity"] and r["status"]=="ok" and r["workers"] is None
    assert set(r["readers"])==set(PINS) and r["readers"][m["system"]]=="ok"
    assert all(b=="ok" or b<0 for b in r["readers"].values())
    assert r["observed"]["rc"]==z and 0<r["observed"]["declared"]<=m["memory"]
    assert fmt.memd_bytes(r["layout"]["memd"])==r["observed"]["declared"]
    blocks = layout(r["layout"],m["n"],z)
    assert len(blocks)==len(r["blocks"])==1
    b = blocks[0]
    code = str(b["codec"])
    assert code==r["blocks"][0]["codec"] and b["tflag"]==r["blocks"][0]["flag"]
    assert [str(leaf["codec"]) for leaf in b.get("leaves",[])]==r["blocks"][0]["leaves"]
    assert r["blocks"][0]["raw"]==m["n"]
    newer = code in ("52","54","56","57","58") or b["tflag"]==15
    assert not newer or m["system"]=="M"
    assert not newer or m["level"]>=(8 if code=="58" else 10)
    assert not (code in ("54","57","58") or b["tflag"]==15) or m["mode"]=="rebuild"
    assert b["tflag"]!=15 or code=="20"
    for pin,v in r["readers"].items():
        assert v==(-1 if newer and pin!="M" else "ok")
    assert bool(r["inner"])==(code in ("20","54","57","58"))
    if code in ("52","56"):
        assert b["python_checked"]
    children = []
    if r["inner"]:
        assert sum(a["size"] for a in r["inner"])==z-52
        for x in r["inner"]:
            assert hashok(x["intermediate"]) and hashok(x["wire"])
            children.extend(layout(x["layout"],x["n"],x["size"]))
            if code=="57":
                assert x["python_checked"]
            if code=="20" and b["tflag"]==15:
                assert x["pdx1"]
    assert r["blocks"][0]["nested"]==[str(a["codec"]) for a in children]
    assert sorted({a["codec"] for a in r["calls"] if a["outcome"]!="bypassed"})==r["eligible"]
    choice = "20/t15" if b["tflag"]==15 else "R12" if "tensor_probe" in r["observed"] and code=="12" else code
    expected = [choice] if choice in ("20/t15","R12","19","20","52","54","56","57","58") else []
    assert [a["codec"] for a in r["calls"] if a["outcome"]=="selected"]==expected
    for a in r["calls"]:
        assert a["raw"]==m["n"] and a["size"]>=0
        assert a["outcome"] in ("bypassed","selected","rejected","declined")
        if a["outcome"]=="selected":
            assert a["size"]>0 and a["codec"] in (code,"20/t15" if code=="20" else "R12" if code=="12" else "")
            assert a["size"]+(52 if a["codec"] in ("19","52","56","R12") else 0)==z
            if a["codec"]=="20/t15":
                assert b["tflag"]==15
        if a["outcome"]=="declined":
            assert not a["size"]
        if a["outcome"]=="rejected":
            assert a["size"]>0


def audit(d):
    plan = each(d,"manifest.jsonl")
    assert plan=={m["id"]:m for m,_ in manifest()} and len(plan)==190
    builds = json.loads((d/"observers.json").read_text())
    for pin in PINS:
        assert builds[pin]["pin"]==PINS[pin]
        for key in ("observed","driver","clean"):
            assert hashok(builds[pin][key])
    raw = each(d,"raw.jsonl")
    assert set(plan)==set(raw)
    trials = {}
    routes, status, failures = Counter(),Counter(),Counter()
    teams, bad_team, nested = 0,[],Counter()
    for k,m in plan.items():
        r = raw[k]
        stock_row(m,r)
        trials[m["key"],m["system"],m["level"],m["mode"],m["t"]] = r
        if m["t"]>1:
            teams += 1
            if r["wire"]!=raw[k[:k.rindex("T")]+"T1"]["wire"]:
                bad_team.append(k)
        for pin,q in r["readers"].items():
            if q!="ok":
                failures[f'{m["system"]}>{pin}:{q}'] += 1
        routes[r["layout"]["route"]] += 1
        nested.update(r["blocks"][0]["nested"])
        for a in r["calls"]:
            status[a["codec"]+"/"+a["outcome"]] += 1
    assert len(trials)==len(plan)
    compared = []
    for k,m in plan.items():
        if m["t"]!=1 or m["system"]!="M" or m["mode"]!="plain":
            continue
        name,level = m["key"], m["level"]
        mm,rr,r0 = [trials[name,p,level,"plain",1] for p in PINS]
        e = trials.get((name,"M",level,"rebuild",1))
        compared.append([name,level,m["n"],mm["layout"]["route"],mm["size"],rr["size"],r0["size"],
                         mm["size"]-rr["size"],mm["size"]-r0["size"],e["layout"]["route"] if e else "",
                         e["size"] if e else "",e["size"]-mm["size"] if e else ""])
    inversions = []
    for (name,pin,level,mode,t),r in trials.items():
        earlier = trials.get((name,pin,level-1,mode,t))
        if earlier and earlier["size"]<r["size"]:
            inversions.append([earlier["id"],r["id"],r["size"]-earlier["size"]])
    videos = each(d,"video.jsonl")
    assert set(videos)=={f"{c}-V{a}" for c in CLIPS for a in range(2)}
    private = []
    for c in CLIPS:
        name = "special-08-"+c
        baseline = [trials[name,p,9,"plain",1] for p in PINS]
        sizes = [x["size"] for x in baseline]
        v0,v1 = [videos[f"{c}-V{a}"] for a in range(2)]
        for arm,r in enumerate((v0,v1)):
            assert r["kind"]==c and r["arm"]==arm
            assert r["checked"] and r["negative_packet"]==6 and r["negative_layout"]==11
            assert set(r["readers"])==set(PINS) and all(x<0 for x in r["readers"].values())
            assert r["source"]==r["restored"]==baseline[0]["restored"]
            assert r["n"]==plan[baseline[0]["id"]]["n"] and r["tn"]==r["n"]+40
            assert r["scored"]==8*51*97*(9 if arm else 3)
            assert len(r["flags"])==36 and r["flags"][:4]==[0]*4
            assert 0<=min(r["flags"])<=max(r["flags"])<=(8 if arm else 2)
            assert hashok(r["layout"]) and hashok(r["wire"])
            assert (r["payload"]==0 and not r["body_sha"]) or (r["payload"]>0 and hashok(r["body_sha"]))
            assert r["fallback"]==(not r["payload"] or r["payload"]+105>=r["n"])
            assert r["size"]==105+(r["n"] if r["fallback"] else r["payload"])
        for b in baseline:
            if b["inner"]:
                assert b["inner"][0]["intermediate"]==v0["layout"]
        a,b = v0["size"],v1["size"]
        private.append([c,v1["n"],*sizes,a,b,b-a,*[b-s for s in sizes],sum(x>=3 for x in v1["flags"]),
                        int(100*b<=98*min(a,*sizes[:2])),int(200*b>=201*a)])
    counts = dict(stock=len(raw),private=len(videos),routes=routes,events=status,nested=nested,
                  team_comparisons=teams,team_mismatch=bad_team,read_failures=failures,
                  plain_M_larger=[x[:2] for x in compared if max(x[7:9])>0],
                  rebuild_larger=[x[:2] for x in compared if x[-1] and x[-1]>0],
                  level_inversions=inversions,private_success=[x[0] for x in private if x[-2]],
                  private_blocks=[x[0] for x in private if x[8]>0 or x[9]>0],
                  private_vs_V0_losses=[x[0] for x in private if x[-1]])
    # Snapshot regressions and positive controls. Never silently change their target.
    assert counts["team_comparisons"]==16 and not bad_team
    assert counts["private_success"]==["pan1","split","cut"]
    assert counts["private_blocks"]==["pan2","pan4","pan3","strobe","static","white"]
    assert not counts["private_vs_V0_losses"]
    assert inversions==[["special-06-members-M-8e-T1","special-06-members-M-9e-T1",3263]]
    assert not counts["rebuild_larger"] and not counts["plain_M_larger"]
    assert [raw[f"special-08-{i}-M-5-T1"]["calls"][0]["outcome"] for i in (1023,1024,1025)]==[
        "bypassed","bypassed","selected"]
    assert raw["special-06-damaged_rst_number-M-10-T1"]["calls"][0]["outcome"]=="declined"
    assert raw["special-08-silence-M-5-T1"]["calls"][0]["outcome"]=="rejected"
    assert raw["special-10-repeat-M-2-T1"]["observed"]["tensor"][0][1:4]==[190011,180819,1]
    assert raw["special-07-mixed-M-10e-T1"]["observed"]["census"]==[[104264,84761,5854,5101,7632]]
    assert raw["special-08-short-M-9-T1"]["calls"][0]["outcome"]=="declined"
    assert videos["white-V1"]["fallback"] and not videos["white-V1"]["payload"]
    def table(header,values):
        s = io.StringIO()
        writer = csv.writer(s,lineterminator="\n")
        writer.writerow(header.split())
        writer.writerows(values)
        return s.getvalue()
    outputs = {"summary.json":json.dumps(counts,indent=2,sort_keys=True)+"\n",
               "stock.csv":table("case level n M_route M R R0 M-R M-R0 Me_route Me Me-M",compared),
               "video.csv":table("case n M R R0 V0 V1 V1-V0 V1-M V1-R V1-R0 shifts pass2 loss05",private)}
    return outputs


if __name__=="__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    target = Path(sys.argv[1]) if len(sys.argv)>1 else HERE
    outputs = audit(target)
    for file,v in outputs.items():
        if len(sys.argv)==3 and sys.argv[2]=="--write":
            (target/file).write_text(v)
        else:
            assert (target/file).read_text()==v,file
    print("190 stock + 18 private diagnostic cells audited")
