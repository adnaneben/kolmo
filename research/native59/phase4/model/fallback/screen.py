#!/usr/bin/env python3
"""Price the fixed fallback on nine public development blocks, untimed."""
import csv
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

here=Path(__file__).resolve().parent
review=Path(os.environ["REVIEW"])
log=review/"evidence/quiet-window.log"
base="c89c88f26e4998b1166c3957dfc8df06e790a025"

def run(*args,**kw):
    if " end " not in log.read_text().splitlines()[-1]:
        sys.exit("Exclusive queue active or unknown")
    return subprocess.run(args,cwd=here,check=True,stdout=subprocess.PIPE,**kw)

def sha(data):
    return hashlib.sha256(data).hexdigest()

def inputs():
    for name in ("mixed.bin","code.x86","bigprog-arm64","gray-big.pgm"):
        yield name,run("git","show",base+":tests/v12/r0.0.2/in/"+name).stdout
    yield "source.tar",run("git","-C",here.parents[4],"archive","--format=tar",base,"src").stdout
    for name,file,off in (("text","enwik8",0),("tar","silesia.tar",80<<20)):
        with (review/"mkt/data"/file).open("rb") as f:
            f.seek(off)
            src=f.read(8<<20)
        for size in [1,8]:
            yield f"{name}{size}",src[:size<<20]

def screen(d):
    with (here.parent/"iteration3.tsv").open() as f:
        prior={r["case"]:r for r in csv.DictReader(f,delimiter="\t")}
    if len(prior)!=9:
        raise ValueError("Expected nine frozen input hashes")
    run(here/"build.sh",d)
    writer=csv.writer(sys.stdout,delimiter="\t",lineterminator="\n")
    writer.writerow("case n sha256 sparse_bytes retry retry_n last_bytes admitted mode "
                    "frame frame_sha256 price p3 m4 c18 delta_p3 delta_m4 delta_c18".split())
    for name,data in inputs():
        old=prior.pop(name)
        if sha(data)!=old["sha256"]:
            raise ValueError("Input mismatch: "+name)
        n=len(data)
        block=d/"raw"
        block.write_bytes(data)
        trial=run(d/"retry",block,"p4",stderr=subprocess.PIPE)
        sparse,retry,last=map(int,trial.stderr.split())
        if retry!=int(not 0<sparse<=7*n//8):
            raise ValueError("Unexpected admission rule")
        admitted=0<last<=7*n//8
        result=trial.stdout
        if result[:2]!=b"M4" or run(d/"m4",block,"cross",input=result).stdout!=result:
            raise ValueError("M4 cross decode mismatch")
        if (not retry or not admitted) and sha(result)!=old["frame_sha256"]:
            raise ValueError("Unchanged routing produced different bytes")
        price=min(len(result),n)
        m4=int(old["price"])
        p3=m4-int(old["delta_p3"])
        ref=m4-int(old["delta_c18"])
        writer.writerow([name,n,sha(data),sparse,retry,n*retry,last,int(admitted),
                         result[2],len(result),sha(result),price,p3,m4,ref,
                         price-p3,price-m4,price-ref])
        sys.stdout.flush()
    if prior:
        raise ValueError("Missing development input")

with tempfile.TemporaryDirectory(dir=here) as folder:
    screen(Path(folder))
