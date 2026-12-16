"""Independent validator and mutation tests for the supplementary D panel."""
# SPDX-License-Identifier: Apache-2.0
import copy
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
D = ROOT.parent/"d"
sys.path.insert(0,str(ROOT.parents[2]/"phase4h/a"))
from control import NAMES


def require(ok, why):
    if not ok:
        raise ValueError(why)


def unique(pairs):
    out = {}
    for k,v in pairs:
        require(k not in out, "duplicate field")
        out[k] = v
    return out


def records(path):
    return [json.loads(s, object_pairs_hook=unique)
            for s in path.read_text().splitlines()]


def indexed(rows):
    lookup = {}
    for row in rows:
        key = row["id"]
        require(isinstance(key, str) and key, "bad key")
        require(key not in lookup, "duplicate cell")
        lookup[key] = row
    return lookup


def size(n):
    return "S0" if n < 4096 else "S1" if n < 1048576 else "S2" if n <= 67108864 else "S3"


def number(x):
    return type(x) is int and x >= 0


def hash_ok(s):
    return isinstance(s, str) and re.fullmatch(r"[0-9a-f]{64}",s)


def block_check(m,b):
    c,f,n = b["codec"],b["tflag"],b["raw"]
    require(number(c) and c in NAMES and c not in {5,15,21,23}, "top-level codec")
    require(number(n) and n > 0 and number(f) and f <= 15, "block")
    if c >= 52 or f == 15:
        require(m["system"]=="M" and m["level"] >= (8 if c==58 else 10), "main-specific")
        if c not in (52,56):
            require(m["mode"]=="rebuild", "rebuild required")
    if c == 31:
        require(m["level"] in (9,10) and m["raw"] >= 131072 and n>65536, "KIMG")
    if c in (0,12,17,31) or c>=52:
        require(f == 0, "invalid transform")
    require(f != 15 or c==20, "PDF")
    require(c != 20 or f in (0,15), "video")
    require(number(b["comp"]) and b["comp"] >= 4, "cost")
    return f"{NAMES[c]}/t{f}"


def check(plan, rows):
    ms, rs = indexed(plan), indexed(rows)
    require(ms and ms.keys() == rs.keys(), "omitted or extra cell")
    for key,m in ms.items():
        r = rs[key]
        require(m["system"] in ("M","R") and m["mode"] in ("plain","rebuild"), "settings")
        require(m["mode"]=="plain" or m["system"]=="M", "ignored RC flag")
        require(number(m["level"]) and 1 <= m["level"] <= 10, "level")
        require(m["threads"] in (1,4,10) and m["cap"]==2**30, "budget")
        require(m["target"] in ("31","53","word"), "target")
        if r["stage"] != "valid":
            require(r["stage"] in ("pending","failed","unsupported","contaminated")
                    and r.get("reason") and not r.get("events"), "unscored")
            continue
        require(number(m["raw"]) and m["raw"] == r["raw"] and m["size"] == size(r["raw"]), "length")
        require(hash_ok(m["source"]) and r["source"] == r["restored"] == m["source"]
                and hash_ok(r["wire"]), "digest")
        blocks = r["blocks"]
        require(sum(b["raw"] for b in blocks)==r["raw"], "coverage")
        require(32+sum(16+b["comp"] for b in blocks)==r["archive"], "frame cost")
        require((",".join(block_check(m,b) for b in blocks) or "EMPTY")==r["route"], "route")
        require(r["wire"] == r["diagnostic"] and r["readers"][m["system"]] == m["source"],
                "diagnostic or writer mismatch")
        for name, sha in r["readers"].items():
            if name in ("M","R","R0") and isinstance(sha,str):
                require(sha == m["source"], "cross-read mismatch")
        if "alternative" in r:
            alt = r["alternative"]
            require(m["threads"]==1 and not m["block"] and alt["restored"] == m["source"]
                    and hash_ok(alt["wire"]), "unmatched alternative")
            other = alt["blocks"]
            require(sum(b["raw"] for b in other)==r["raw"] and
                    32+sum(16+b["comp"] for b in other)==alt["archive"], "alternative frame")
            require((",".join(block_check(m,b) for b in other) or "EMPTY")==alt["route"], "alternative route")
            best = min(r["archive"],alt["archive"])
            require(r["regret"] == r["archive"]-best and
                    abs(r["pct_best"]-100*r["regret"]/best)<1e-10, "regret")
        events = r["events"]
        target = m["target"]
        require(len(events) == (1 if target == "53" else len(blocks)), "event count")
        for j,event in enumerate(events):
            b = blocks[j]
            require(event["route"] == target and event["block"]==j and event["nested"] is False, "target")
            trace = r["trace"]
            if target == "31":
                calls = [c for c in trace.get("kimg",[]) if c[0]==j]
                require(len(calls)<=1, "duplicate trial")
                attempted = bool(calls)
                selected = b["codec"]==31
                z = calls[0][1] if calls else 0
                if attempted:
                    require(m["level"] in (9,10) and m["raw"]>=131072 and b["raw"]>65536
                            and calls[0][3] and selected==(0<z<calls[0][2]), "invalid KIMG trial")
                if selected:
                    require(z==b["coded_bytes"], "wrong KIMG bytes")
            elif target == "53":
                attempted = bool(trace.get("layout"))
                selected = b["codec"] == 53
                body = trace.get("sqltrial",[[0,0,0]])[0][2]
                z = body+52 if body>0 else 0
                if selected:
                    require(z==r["archive"], "wrong SQLite bytes")
            else:
                attempted = bool(trace.get("word"))
                selected = b["tflag"]==9
                z = b["transformed"] if selected else max(0, trace.get("word",[[0,0]])[0][1])
            require(not selected or attempted, "unattempted selection")
            result = ("selected" if selected else "bypassed" if not attempted else
                      "rejected" if z else "declined")
            require(event["outcome"] == result and event["size"] == z, "false outcome")
            require(event["affected"] == ((m["raw"] if target=="53" else b["raw"]) if selected else 0),
                    "affected bytes")


def mutations(plan,rows):
    check(plan, rows)
    records_by_id = indexed(rows)
    good = next(m for m in plan if m["system"]=="R" and
                records_by_id[m["id"]]["stage"]=="valid")
    row = records_by_id[good["id"]]
    def corrupt(tag, expected, plans, outcomes):
        try:
            check(plans,outcomes)
        except ValueError as err:
            if str(err)!=expected:
                raise
            print("rejected",tag)
            return
        raise AssertionError("validator accepted "+tag)

    corrupt("duplicate plan key","duplicate cell",[good,good],[row])
    corrupt("duplicate observation","duplicate cell",[good],[row,row])
    corrupt("omission","omitted or extra cell",[good],[])
    corrupt("mislabeled route","route",[good],[dict(row,route="invented")])
    corrupt("ignored rebuild flag","ignored RC flag",[dict(good,mode="rebuild")],[row])
    corrupt("invalid restore","digest",[good],[dict(row,restored="0"*64)])
    corrupt("changed wire hash","diagnostic or writer mismatch",[good],[dict(row,wire="0"*64)])
    corrupt("dropped bytes","frame cost",[good],[dict(row,archive=row["archive"]-1)])
    fake = copy.deepcopy(row)
    event = fake["events"][0]
    if event["outcome"] == "declined":
        event["size"] = 1
    else:
        event.update(outcome="declined",size=0)
    corrupt("false decline","false outcome",[good],[fake])
    print("checked",len(rows),"D rows")


if __name__=="__main__":
    plan = records(D/"plan.jsonl")
    rows = records(D/"rows.jsonl")
    require(len(plan)==117, "unexpected plan length")
    mutations(plan, rows)
