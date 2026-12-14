#!/usr/bin/env python3
"""Cross-code and record peak process RSS. Darwin only. No wall or CPU timing."""
from pathlib import Path
import csv,hashlib,os,subprocess as sp,sys,tempfile
root=Path(__file__).resolve().parents[1]
repo=Path(sys.argv[1]).resolve()
log=Path(sys.argv[2]).resolve()
def run(*args,**opts):
    if " start " in log.read_text().splitlines()[-1]:
        sys.exit("timing queue active")
    return sp.check_output(args,cwd=root,**opts)
def check(b):
    if not b: raise RuntimeError("mismatch")
def read_table(name,key):
    with (root/name).open() as f:
        return {r["input"]:(r["fnv"],int(r[key])) for r in csv.DictReader(f,delimiter="\t")}
pins=read_table("results.tsv","adaptive")
pins.update(read_table("scale.tsv","adaptive_frame"))
check(len(pins)==39)
rows=[]
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    for name in ["inputs.c","indep.h"]:
        (d/name).write_bytes(run("git","-C",repo,"show",
           "a17e897820d26f779a4a292ae178a443b9196d21:tests/independence/"+name))
    arches=["arm64","x86_64"]
    for arch in arches:
        run("./build.sh",d/arch,"-I"+tmp,"validation/frozen.c",d/"inputs.c",
            env=dict(os.environ,P3_FLAGS="-O3 -ffp-contract=off -arch "+arch))
        check(run("lipo","-archs",d/arch).strip().decode()==arch)
    for i,(name,(fnv,expected)) in enumerate(pins.items()):
        metrics=[]
        frames=[d/f"{i}-{a}.bin" for a in arches]
        for op in ["encode","decode"]:
            for j,arch in enumerate(arches):
                path=frames[j if op=="encode" else 1-j]
                z,mode,arena,rss=map(int,run(d/arch,name,fnv,op,path).split())
                check(z==expected and z==path.stat().st_size)
                metrics.append((z,mode,arena,rss))
        raw=frames[0].read_bytes()
        check(raw==frames[1].read_bytes() and len(set(v[:2] for v in metrics))==1)
        check(metrics[0][2]==metrics[1][2] and metrics[2][2]==metrics[3][2])
        rows.append([name,fnv,expected,metrics[0][1],hashlib.sha256(raw).hexdigest(),
                     metrics[0][2],metrics[2][2],*[v[3] for v in metrics]])
w=csv.writer(sys.stdout,delimiter="\t",lineterminator="\n")
w.writerow("input fnv frame mode sha256 enc_arena dec_arena arm_enc_rss translated_enc_rss arm_dec_rss translated_dec_rss".split())
w.writerows(rows)
