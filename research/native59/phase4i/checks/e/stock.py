"""Run one named partition, preserving earlier attempts and refusing duplicates."""
# SPDX-License-Identifier: Apache-2.0
from hashlib import sha256
from pathlib import Path
import json
import struct
import subprocess
import sys
import traceback
from cases import ROOT, TEST, HERE, manifest
from observe import H, ENV, PINS
import control
sys.path.insert(0, str(TEST))
import format_reference as fmt
import kjpg_reference as jpeg
import kmp3_reference as mp3
import kcol_reference as column


def sha(data):
    return sha256(data).hexdigest()


def emit(path, row):
    with path.open("a") as f:
        print(json.dumps(row, sort_keys=True, separators=(",",":")), file=f)


def observation(s, d, m, data):
    pin, n, t, lv, rb = m["system"], len(data), m["t"], m["level"], m["mode"]=="rebuild"
    argv = [str(d/pin/"observed"), "encode", "0", str(lv), str(t), str(int(rb)),
            str(n),str(n),str(m["cap"])]
    proc = subprocess.run(argv, input=data, capture_output=True, env=ENV, check=True)
    traces = {}
    for line in proc.stderr.decode().splitlines():
        k, *args = line.split()
        if k == "special":
            traces.setdefault(args[0], []).append(list(map(int,args[1:])))
        else:
            assert k in ("declared","rc"), line
            traces[k] = int(args[0])
    for key, value in traces.items():
        if isinstance(value,list):
            value.sort()
    wire = proc.stdout
    rc, stock, info = control.invoke(s,pin,"clean","encode",0,lv,t,rb,n,data,m["cap"])
    assert 0 < len(wire) == traces["rc"] == rc and stock == wire
    assert 0 < traces["declared"] == info["declared"] == fmt.memd_bytes(wire[11]) <= m["memory"]
    readers = {}
    for rd in PINS:
        err, restored = control.decode(s,rd,wire,n,t)
        if err == 0:
            assert restored == data and sha(restored) == m["source"]
            readers[rd] = "ok"
        else:
            assert rd != pin and err < 0 and not restored
            readers[rd] = err
    parts, inner = examine(s,pin,t,wire,data)
    blocks = [dict(codec=str(b["codec"]), flag=b["tflag"],raw=b["raw"],
                   leaves=[str(leaf["codec"]) for leaf in b.get("leaves",[])],
                   nested=[str(sub["codec"]) for q in inner for sub in q["layout"]["blocks"]])
              for b in parts["blocks"]]
    chosen = {b["codec"] for b in blocks}
    tests = []
    def trial(code, size, success=None, bypass=False):
        if success is None:
            success = code in chosen
        how = "bypassed" if bypass else ("selected" if success else "rejected" if size > 0 else "declined")
        tests.append(dict(codec=code,raw=n,size=max(0,size),outcome=how))
    for _,z,*_ in traces.get("pcm",[]): trial("19",z)
    for _,z,*_ in traces.get("mp3",[]): trial("56",z)
    for _,z,ref,lost,tried in traces.get("jpeg",[]): trial("52",z,bypass=not tried)
    if "video_probe" in traces:
        z = traces.get("video",[[0,0,0]])[0][2]
        trial("20",z+52 if z>0 else 0)
    if "tensor_probe" in traces:
        for _,z,pc,full,w in traces.get("tensor",[]):
            trial("R12",z,"12" in chosen and bool(z) and not (0<pc<z))
        if "tensor" not in traces: trial("R12",0,False)
    if "font" in traces:
        z = traces["font"][0][1]
        trial("54",z+52 if z>0 else 0)
    if "column_probe" in traces:
        trial("57",traces.get("column_net",[[0,0]])[0][1])
    if "srb" in traces:
        vals = traces.get("srb_net",[[0,0,0]])[0]
        priced = [z+52 for z in vals[1:3] if z>0]
        trial("58",min(priced, default=0))
    if "census" in traces:
        trial("20/t15",traces.get("pdf_net",[[0,0]])[0][1], "20" in chosen,
              bypass="pdf" not in traces)
    actual = "20/t15" if m["target"]=="20/15" else m["target"]
    if actual not in {c["codec"] for c in tests}:
        # Unsupported on R/R0 is absence of a feature, never a decline.
        if pin=="M" or actual in ("19","20"):
            trial(actual,0,False,True)
    return dict(id=m["id"],status="ok", size=len(wire),wire=sha(wire),restored=sha(data),
                blocks=blocks,workers=None,eligible=sorted({q["codec"] for q in tests if q["outcome"]!="bypassed"}),
                calls=tests,observed=traces,readers=readers,alternatives=[],layout=parts,inner=inner,
                parity=True)


def examine(s,pin,t,wire,data):
    parts = control.layout(wire, len(data))
    inner = []
    if wire[44] in (54,58):
        # The existing container reference omits both IDs. Parse those explicitly.
        assert fmt.r32(wire,20)==1 and not wire[10] and not wire[45] and wire[48:52]==bytes(4)
        assert fmt.crc32c(wire[:28]+wire[32:48]) == fmt.r32(wire,28)
        assert fmt.khash64(data,0x637a6e31) & 0xffffffff == fmt.r32(wire,40)
    else:
        assert fmt.check_frame(wire,data)==len(parts["blocks"])
    ro = 0
    for block in parts["blocks"]:
        c, offset = block["codec"], block["coded_offset"]
        reference = data[ro:ro+block["raw"]]
        ro += block["raw"]
        body = wire[offset:offset+block["coded_bytes"]]
        if c in (52,56):
            assert (jpeg.kjpg if c==52 else mp3.kmp3)(body,len(reference)) == reference
            block["python_checked"] = True
        if c not in (20,54,57,58):
            continue
        assert len(parts["blocks"]) == 1
        while body:
            assert body[:4]==b"CZN1"
            nb = fmt.r32(body,20)
            size = 32+16*nb+sum(fmt.r32(body,36+16*i) for i in range(nb))
            assert 48 <= size <= len(body) and (c==54 or size==len(body))
            unit,body = body[:size],body[size:]
            count = fmt.r64(unit,12)
            assert 0 < count <= 16*len(data)+(2<<20)
            rc, x = control.decode(s,pin,unit,count,t)
            assert rc==0 and len(x)==count
            assert fmt.check_frame(unit,x,nested=True)==nb
            meta = dict(size=size,n=count,wire=sha(unit),intermediate=sha(x),
                        layout=control.layout(unit,count))
            if c==57:
                restored, scratch = column.inverse(x,len(data))
                assert restored == data
                meta.update(python_checked=True,page_scratch=scratch)
            if c==20 and block["tflag"]==15:
                assert x[:4]==b"PDX1"
                meta.update(pdx1=True)
            if c==58:
                assert x[:4]==b"SRB1"
            inner.append(meta)
        assert sum(z["size"] for z in inner)==len(wire)-52
    return parts, inner


def run(s,d,section):
    rows = list(manifest())
    assert len(rows)==190 and len({m["id"] for m,_ in rows})==190
    if section=="manifest":
        assert not (d/"manifest.jsonl").exists()
        for m,data in rows:
            emit(d/"manifest.jsonl",m)
        return
    assert [m for m,_ in rows] == [json.loads(x) for x in (d/"manifest.jsonl").read_text().splitlines()]
    observed = d/"raw.jsonl"
    prior = {json.loads(x)["id"] for x in observed.read_text().splitlines()} if observed.exists() else set()
    for i,(m,data) in enumerate(rows):
        if m["id"] in prior or not (int(section)*10 <= i < 10+int(section)*10):
            continue
        try:
            o = observation(s,d,m,data)
        except Exception:
            err = traceback.format_exc()
            emit(d/"attempts.jsonl",dict(id=m["id"],error=err))
            raise
        emit(observed,o)
        print(i,m["id"],o["size"],o["layout"]["route"],flush=True)


if __name__=="__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    run(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve(),sys.argv[3])
