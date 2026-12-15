"""Generated Phase 4I development edges on automatic stock routes only.

Run edge.py plan OUT, then edge.py NAME OUT LIB once per name in CASES.
Verify the complete records with edge.py verify OUT. Keep all derivatives
in one exposed family per recipe. No transfer or independent evaluation.
"""
# SPDX-License-Identifier: Apache-2.0
import json
from pathlib import Path
import random
import struct
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from lab import cell, encode, system

KiB = 1024
CASES = ("pgm-small", "pgm-at", "pgm-large", "pixels-small", "pixels-at",
         "pixels-large", "ppm-colour", "ppm-flat", "xml-small", "xml-at", "xml-large",
         "sql-small", "sql-at", "sql-large")
TEAMS = {"pgm-at", "ppm-colour", "xml-at", "sql-at"}
SIDE = dict(small=-1, at=0, large=1)
SEED = dict(pgm=51011, pixels=51012, ppm=51013, xml=51014, sql=51015)


def image(recipe, variant, rng):
    # A 65537-byte full raster is impossible (prime, minimum row width 2,
    # minimum height 4). Use the closest larger legal raster, 198 * 331.
    if recipe == "pixels":
        w,h = dict(small=(255,257), at=(256,256), large=(198,331))[variant]
    elif recipe == "pgm":
        w,h = 511,256
    else:
        w,h = 271,171
    channels = 3 if recipe == "ppm" else 1
    npx = channels*w*h
    magic = "P6" if channels == 3 else "P5"
    base = f"{magic}\n#".encode()
    tail = f"\n{w} {h}\n255\n".encode()
    n = 128*KiB + (SIDE[variant] if recipe == "pgm" else 0)
    if channels == 3:
        n = npx+len(base)+len(tail)+16
    header = base + b"."*(n-npx-len(base)-len(tail)) + tail
    body = bytearray()
    for y in range(h):
        for x in range(w):
            if channels == 1:
                body.append((x//3 + y//2 + (x*y//411) + rng.randrange(9)) & 255)
            elif variant == "flat":
                body.extend((31,76,137))
            else:
                # Smoothly varying, correlated channels with shared grain.
                l = 50 + x//4 + y//4 + (x*y//731) + rng.randrange(-9,10)
                body.extend((l + y//11, l + rng.randrange(-2,3), l - x//14))
    assert len(body) == npx and len(header) + npx == n
    return bytes(header+body), dict(width=w, height=h, stride=w*channels, channels=channels,
                                    pixels=npx, header=len(header))


def text(recipe, variant, rng):
    xml = recipe == "xml"
    prefix = ('<r:catalog xmlns:r="urn:items">\n' if xml else
              "CREATE TABLE item (i INTEGER, title TEXT, quantity INTEGER);\n")
    suffix = "</r:catalog>\n" if xml else ""
    raw = bytearray(prefix.encode())
    n = 64*KiB + SIDE[variant]
    # Use the same data at all three lengths, varying only legal whitespace.
    words = ("market harbour compass merchant tomorrow passenger village window "
             "morning garden orchard captain passenger marble avenue station").split()
    for i in range(n):
        name = " ".join(rng.choice(words) for _ in range(4 + i%5))
        if xml:
            line = f'<r:item n="{i}">محطة القاهرة {name} &amp; مكتبة</r:item>\n'
        else:
            quantity = "NULL" if i%7 == 0 else str(rng.randrange(1000))
            line = f"INSERT INTO item VALUES ({i},'O''Brien {name}',{quantity});\n"
        b = line.encode()
        if len(raw) + len(b) + len(suffix) > 65535:
            break
        raw.extend(b)
    raw.extend(suffix.encode())
    raw.extend(b" " * (n-len(raw)))
    data = bytes(raw)
    assert len(data) == n
    if xml:
        assert len(ET.fromstring(data)) == i
    hi = sum(v >= 128 for v in data)
    assert (hi*20 >= n) == xml
    return data, dict(records=i, high_bytes=hi, word_length_gate=n >= 65536,
                      word_probe_threshold_pct=85 if xml else 99)


def generate(name):
    recipe, variant = name.split("-")
    rng = random.Random(SEED[recipe])
    category = {"xml":1, "sql":2}.get(recipe,5)
    kind = {"pgm":"pgm", "pixels":"pgm", "ppm":"ppm", "xml":"xml", "sql":"sql"}[recipe]
    x, meta = (image if category == 5 else text)(recipe,variant,rng)
    item = dict(id="edge-"+name, category=category, split="edges", kind=kind, seed=SEED[recipe])
    return item, x, meta


def plans(name, item, x):
    for pin in ("M","R"):
        levels = (8,9,10) if item["category"] == 5 else (5,8,9,10)
        for level in levels:
            for t in ((1,4,10) if name in TEAMS and level == 9 else (1,)):
                yield cell(item,x,pin,level,t)


def manifest():
    for name in CASES:
        item, x, _ = generate(name)
        yield from plans(name,item,x)


def annotate(o, m, f, meta):
    o["edge"] = dict(meta)
    if m["category"] != 5:
        return
    # One unsegmented image in these fixtures. Any other layout requires
    # its own per-block overlap calculation and a new trace attribution.
    assert len(o["blocks"]) == 1
    b, detail = o["blocks"][0], o["detail"][0]
    trial = [v for v in o["calls"] if v["codec"] == "31"]
    assert len(trial) <= 1
    reasons = []
    if m["level"] == 8:
        reasons.append("MAX sublevel 1")
    if m["n"] < 128*KiB:
        reasons.append("file below 128 KiB")
    if meta["pixels"] <= 64*KiB:
        reasons.append("pixel overlap at most 64 KiB")
    if not trial:
        assert b["codec"] != "31"
        if reasons:
            o["bypassed"] = ["31"]
        outcome = "bypassed" if reasons else "no recorded KIMG call"
    else:
        assert not reasons
        c = trial[0]
        assert c["raw"] == m["n"]
        if b["codec"] == "31":
            outcome = "selected"
            assert c["size"] == detail["coded_bytes"] < b["raw"]
            z = detail["coded_offset"]
            version,channels,transform,pad,stride,phase,head,pixels,zero = struct.unpack_from("<4B5I",f,z)
            assert version == 2 and channels == meta["channels"] and transform <= 2 and not pad and not zero
            assert (stride,phase,head,pixels) == (meta["stride"],0,meta["header"],meta["pixels"])
            o["edge"].update(phase=phase, colour_transform=transform)
        elif c["size"]:
            outcome = "rejected"
            # The emitted rival's metadata is paid and the plan costs 4 in either arm.
            assert c["size"] >= detail["comp"] - 4
        else:
            outcome = "declined"
        c["outcome"] = outcome
    o["edge"].update(kimg=outcome, reasons=reasons)


def read(path):
    return [json.loads(s) for s in path.read_text().splitlines()]


def main(action, out, lib=None):
    plan, obs = out/"edge-plan.jsonl", out/"edge-obs.jsonl"
    if action == "plan":
        out.mkdir(parents=True,exist_ok=True)
        rows = list(manifest())
        assert len(rows) == len({m["id"] for m in rows}) == 112
        with plan.open("x") as f:
            f.writelines(map(encode, rows))
        print(len(rows), "planned cells", *CASES)
        return
    rows = read(plan)
    seen = {o["id"]:o for o in read(obs)} if obs.exists() else {}
    if action == "verify":
        assert rows == list(manifest())
        assert len(read(obs)) == len(seen) == len(rows)
        groups = {}
        for m in rows:
            o = seen[m["id"]]
            assert o["status"] == "ok" and o["trace_equal"] and o["restored"] == m["source"]
            assert all(v == m["source"] for v in o["readers"].values())
            group = m["key"],m["system"],m["level"]
            assert groups.setdefault(group,o["wire"]) == o["wire"]
        print(len(rows), "cells verified", len(groups), "conditions before thread replication")
        return
    assert action in CASES and lib
    item, x, meta = generate(action)
    selected = [r for r in rows if r["key"] == item["id"]]
    assert selected == list(plans(action,item,x))
    for m in selected:
        if m["id"] in seen:
            continue
        o = None
        try:
            o, f = system(lib,m,x)
            annotate(o,m,f,meta)
        except Exception as exc:
            if o is None:
                o = dict(id=m["id"],size=None,wire=None,restored=None,workers=None,
                         blocks=[],calls=[],eligible=[],alternatives=[])
            o.update(status="failed",reason=repr(exc))
        with obs.open("a") as dst:
            dst.write(encode(o))
        print(m["id"],o["status"],o["size"],[b["codec"]+"/t"+str(b["flag"]) for b in o["blocks"]],
              o.get("edge",{}).get("kimg",""),o["reason"],flush=True)
        if o["status"] != "ok":
            raise RuntimeError(m["id"])


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Assertions required")
    main(sys.argv[1], *map(Path,sys.argv[2:]))
