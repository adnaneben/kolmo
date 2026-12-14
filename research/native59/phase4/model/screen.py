#!/usr/bin/env python3
"""Untimed size screen. Use a prepared reference, never its run command."""
import csv, hashlib, os, subprocess, sys, tempfile
from pathlib import Path
here = Path(__file__).resolve().parent
root = here.parents[3]
v = Path(os.environ["REVIEW"])
ref = v / "independence/baseline-c89c88f2/bin/stage_bench-ref"
log = v / "evidence/quiet-window.log"
base = "c89c88f26e4998b1166c3957dfc8df06e790a025"
def sha(src):
    return hashlib.sha256(src).hexdigest()
def run(*args,**kw):
    if " end " not in log.read_text().splitlines()[-1]:
        sys.exit("Exclusive queue active or unknown, defer work")
    return subprocess.check_output(args,cwd=here,**kw)
def git(file):
    return run("git","-C",root,"show",base+":"+file)
def samples():
    for name in ("mixed.bin","code.x86","bigprog-arm64","gray-big.pgm"):
        yield name,git("tests/v12/r0.0.2/in/"+name)
    yield "source.tar",run("git","-C",root,"archive","--format=tar",base,"src")
    for name,path,off in (("text","enwik8",0),("tar","silesia.tar",80<<20)):
        with (v/"mkt/data"/path).open("rb") as f:
            f.seek(off)
            data=f.read(8<<20)
            if len(data)!=8<<20: raise ValueError("Short input")
            for m in [1,8]:
                yield f"{name}{m}",data[:m<<20]
def screen(d):
    if sha(ref.read_bytes())!="f59d27cffa8b4f13c58f0609721fa91a6a1270960af667bb06e1208df0ce99a7":
        raise ValueError("Unpinned reference")
    writer=csv.writer(sys.stdout,delimiter="\t",lineterminator="\n")
    writer.writerow("case n sha256 c18_rc recipe header_mode filtered_n frame frame_sha256 price delta_c18".split())
    for name,data in samples():
        block=d/"raw"
        block.write_bytes(data)
        run(ref,"prep",block,d/"r")
        meta=dict(line.split() for line in (d/"r.meta").read_text().splitlines())
        rc=int(meta["c18_rc"])
        if int(meta["n"])!=len(data) or (rc<=0 and rc!=-3): raise ValueError(meta)
        baseline=min(rc,len(data)) if rc>0 else len(data)
        for recipe in ["identity","p3","p4"]:
            frame=run(d/("p3" if recipe=="identity" else recipe),block,recipe)
            price=min(len(frame),len(data))
            writer.writerow([name,len(data),sha(data),rc,recipe,frame[2],
                             int.from_bytes(frame[8:12],"little"),len(frame),sha(frame),price,price-baseline])
            sys.stdout.flush()
def ablate(d):
    writer=csv.writer(sys.stdout,delimiter="\t",lineterminator="\n")
    writer.writerow("case n sha256 d descriptor residual_krans residual_krange direct4 residual1 residual4 m4_filter_coder frame frame_sha256 price delta_p3 delta_c18".split())
    with (here/"iteration1.tsv").open() as f:
        rows={r["case"]:r for r in csv.DictReader(f,delimiter="\t") if r["recipe"]=="p3"}
    for name,data in samples():
        saved=rows[name]
        if sha(data)!=saved["sha256"]: raise ValueError("Different input")
        block=d/"raw"
        block.write_bytes(data)
        values=list(map(int,run(d/"ablate",block).split()))
        frame=run(d/"m4",block,"p4")
        if frame[:2]!=b"M4": raise ValueError("Wrong magic")
        price=min(len(frame),len(data))
        writer.writerow([name,len(data),sha(data),*values,frame[2],len(frame),sha(frame),
                         price,price-int(saved["price"]),price-int(saved["c18_rc"])])
        sys.stdout.flush()
def transfer(d):
    run(here/"build.sh",d)
    bins=[]
    for arch in ["arm64","x86_64"]:
        dest=d/arch
        dest.mkdir()
        run(here/"ablate.sh",dest,env=dict(os.environ,ARCH=arch))
        exe=dest/"m4"
        if run("lipo","-archs",exe).decode().strip()!=arch:
            raise ValueError("Unexpected architecture")
        bins.append(exe)
    writer=csv.writer(sys.stdout,delimiter="\t",lineterminator="\n")
    writer.writerow("case n sha256 c18 p3 mode frame frame_sha256 price delta_p3 delta_c18 cross sparse_mode sparse_frame sparse_price sparse_sha256".split())
    fixtures=here.parents[1]/"phase3/validation"
    with (fixtures/"cross.tsv").open() as f:
        rows={r["input"]:r for r in csv.DictReader(f,delimiter="\t") if r["variant"]=="adaptive"}
    cases=(fixtures/"inputs.txt").read_text().splitlines()
    if len(rows)!=12 or set(rows)!=set(cases): raise ValueError("Wrong cohort")
    for name in cases:
        saved=rows[name]
        data=git(name)
        if sha(data)!=saved["sha256"]: raise ValueError("Different input")
        block=d/"raw"
        block.write_bytes(data)
        oldframe=run(d/"p3",block,"p3")
        if sha(oldframe)!=saved["frame_sha256"]: raise ValueError("P3 mismatch")
        sparse=run(d/"p4",block,"p4")
        frames=[run(exe,block,"m4") for exe in bins]
        frame=frames[0]
        if frame!=frames[1] or frame[:2]!=b"M4": raise ValueError("Frame mismatch")
        for exe,from_other in zip(bins,reversed(frames)):
            if run(exe,block,"cross",input=from_other)!=frame: raise ValueError("Cross failed")
        price=min(len(frame),len(data))
        old,ref=int(saved["candidate"]),int(saved["c18"])
        writer.writerow([name,len(data),sha(data),ref,old,frame[2],len(frame),sha(frame),
                         price,price-old,price-ref,"pass",sparse[2],len(sparse),min(len(data),len(sparse)),sha(sparse)])
        sys.stdout.flush()
with tempfile.TemporaryDirectory(dir=here) as folder:
    temp=Path(folder)
    if sys.argv[1:]==["transfer"]:
        transfer(temp)
    elif sys.argv[1:]==["ablate"]:
        run(here/"ablate.sh",temp)
        ablate(temp)
    else:
        run(here/"build.sh",temp)
        screen(temp)
