"""128 MiB ceiling check. Compare whole frames within a policy."""
from pathlib import Path
import os, hashlib, subprocess, tempfile
root=Path(__file__).resolve().parents[3]
d=root/os.environ.get("P4X_BUILD","build/p4x")
with tempfile.TemporaryDirectory() as t:
    raw=Path(t)/'zeros'
    with raw.open('wb') as f: f.truncate(128<<20)
    print('implementation,policy,threads,n,stored,frame,encode_heap,decode_heap,sha256,inner_sha256')
    expected={}
    for impl,mode,t in [('ref','4','1'),('full','4','2'),('ref','safe','1'),('full','safe','2')]:
        path=raw.parent/impl
        result=subprocess.check_output([d/impl,mode,t,raw,path],text=True).split()
        b=path.read_bytes()
        print(impl,mode,t,raw.stat().st_size,*result[2:6],hashlib.sha256(b).hexdigest(),
              hashlib.sha256(b[20:]).hexdigest(),sep=',')
        if impl=='ref': expected[mode]=b
        elif b!=expected[mode]: raise ValueError("same-policy output mismatch")
    if expected['4'][20:]!=expected['safe'][20:]: raise ValueError("different inner zero stream")
