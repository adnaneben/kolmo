#!/usr/bin/env python3
"""Untimed, two-way Darwin frame checks. Run from any directory."""
from pathlib import Path
import hashlib, subprocess as sp, tempfile, os, sys, csv
phase=Path(__file__).resolve().parent.parent
root=phase.parents[2]
base="c89c88f26e4998b1166c3957dfc8df06e790a025"
head="3e56814c8681199d614523a870a0e0cb554021a9"
package=root.parent/"native59-phase3-window1"
ref=Path(sys.argv[1]).resolve()
log=Path(sys.argv[2]).resolve()
def idle():
    if " start " in log.read_text().splitlines()[-1]:
        sys.exit("Exclusive queue is active. Defer this run.")
def sha(data):
    return hashlib.sha256(data).hexdigest()
def run(*args,**kwargs):
    idle()
    return sp.check_output(args,cwd=phase,**kwargs)
def require(cond):
    if not cond: raise RuntimeError("check failed")
def git(path):
    return run("git","-C",root,"show",path)
def verify():
    require(sha(ref.read_bytes())=="f59d27cffa8b4f13c58f0609721fa91a6a1270960af667bb06e1208df0ce99a7")
    require(sha((package/"SHA256SUMS").read_bytes())=="e9af46ea8e593339dea200f7bd1dfb6b1023031d3968f9a70ac87590a419c1dc")
    require((package/"build.txt").read_text().splitlines()[0]==head)
    for manifest,basepath in (("SHA256SUMS",package),("source.sha256",phase)):
        for line in (package/manifest).read_text().splitlines():
            digest,name=line.split(maxsplit=1)
            p=(basepath/name).resolve()
            require(sha(p.read_bytes())==digest)
            if manifest=="source.sha256":
                require(sha(git(head+":"+p.relative_to(root).as_posix()))==digest)
    require((package/"p3-native").read_bytes()==(package/"p3-native-aa").read_bytes())
verify()
variants=["adaptive","mixed","fast","split","sampled"]
cases=(phase/"validation/inputs.txt").read_text().splitlines()
require(len(set(cases))==len(cases)==12)
result=[]
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    arm=package/"p3-native"
    x86=d/"x86"
    run("./build.sh",x86,"queue/driver.c","queue/stage.c",
        env=dict(os.environ,P3_FLAGS="-O3 -arch x86_64 -ffp-contract=off"))
    for exe,arch in [(arm,"arm64"),(x86,"x86_64")]:
        require(run("lipo","-archs",exe).strip().decode()==arch)
    print("Verified package, pinned sources, executable architecture and reference",file=sys.stderr)
    for j,name in enumerate(cases):
        source=git(base+":"+name)
        raw=d/"input"
        raw.write_bytes(source)
        prefix=d/"ref"
        run(ref,"prep",raw,prefix)
        meta=dict(line.split() for line in (d/"ref.meta").read_text().splitlines())
        rc=int(meta["c18_rc"])
        require(int(meta["n"])==len(source) and (rc>0 or rc==-3))
        cost=min(rc,len(source)) if rc>0 else len(source)
        for variant in variants:
            a=d/f"arm{j}"
            b=d/f"x86{j}"
            for exe,pre in [(arm,a),(x86,b)]:
                run(exe,"prep",variant+"_enc",pre,"1",raw)
            frame=Path(f"{a}.{variant}.p3").read_bytes()
            require(frame==Path(f"{b}.{variant}.p3").read_bytes())
            for exe,pre in [(arm,b),(x86,a)]:
                run(exe,"check",variant+"_dec",pre,"1",raw)
                if variant=="sampled":
                    run(exe,"check",variant+"_dec",pre,"4",raw)
            price=min(len(source),len(frame))
            result.append([name,sha(source),len(source),rc,cost,variant,frame[2],frame[3],
                           len(frame),price,price-cost,sha(frame)])
    require(len(result)==60)
out=csv.writer(sys.stdout,delimiter="\t",lineterminator="\n")
out.writerow("input sha256 n c18_rc c18 variant mode log frame_bytes candidate delta frame_sha256".split())
out.writerows(result)
for variant in variants:
    selected=[r for r in result if r[5]==variant]
    print(variant,*(sum(r[i] for r in selected) for i in [2,4,9,10]),
          [sum((r[10]>0)-(r[10]<0)==j for r in selected) for j in [-1,1,0]],file=sys.stderr)
