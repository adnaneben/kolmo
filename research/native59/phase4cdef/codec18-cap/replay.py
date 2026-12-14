# SPDX-License-Identifier: Apache-2.0
"""Untimed codec 18 payload checks and a lower bound on live allocation requests."""
import csv
import ctypes as C
import hashlib
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
MAIN = '8e2d15029a09eebb9060f473a774c944774304c8'
MIB = 1 << 20
SHA = lambda b: hashlib.sha256(b).hexdigest()


def prepare(folder):
    os.chdir(ROOT)
    if sys.platform == 'darwin':
        libc = C.CDLL(None)
        if libc.pthread_set_qos_class_self_np(9, 0) or libc.qos_class_self() != 9:
            raise SystemExit('background QoS required')
    elif os.getpriority(os.PRIO_PROCESS, 0) != 19:
        raise SystemExit('use nice -n 19')
    subprocess.run(['git', 'diff', '--exit-code', MAIN, '--', 'src/codecs', 'src/algo',
                    'src/core/memneed.c', 'src/core/blocks.c', 'src/transforms/graph.c',
                    'tests/independence/inputs.c'], check=True)
    os.environ['KOLMO_NO_HUGEPAGE'] = '1'
    base = [os.getenv('CC','cc'), '-O2', '-std=gnu11', '-fPIC', '-Isrc', '-Itests/independence']
    obj = folder/'probe.o'
    subprocess.run(base + ['-Wall', '-Wextra','-Werror','-c', HERE/'probe.c', '-o', obj], check=True)
    so = folder/'probe.so'
    subprocess.run(base + ['-dynamiclib' if sys.platform=='darwin' else '-shared', obj,
                    'src/algo/sais/sais.c', 'src/algo/lzp.c', 'src/algo/par.c',
                    'tests/independence/inputs.c','-lpthread','-o',so],check=True)
    lib = C.CDLL(str(so))
    for f in (lib.stage_peak,lib.model_size,lib.wide_extra): f.restype=C.c_size_t
    lib.indep_make_input.argtypes=[C.c_char_p, C.POINTER(C.c_int)]
    lib.indep_make_input.restype=C.c_void_p
    lib.cap_encode.argtypes=[C.c_void_p,C.c_int,C.c_void_p,C.c_size_t,C.c_int,C.c_int,C.c_int]
    lib.kolmo_bwt_decompress.argtypes=[C.c_void_p,C.c_size_t,C.c_void_p,C.c_int,C.c_int]
    assert lib.wide_extra()==1093
    return lib


def sample(lib,name):
    count=C.c_int()
    ptr=lib.indep_make_input(name.encode(),C.byref(count))
    assert ptr
    try:
        return C.string_at(ptr,count.value)
    finally:
        C.CDLL(None).free(C.c_void_p(ptr))


def probe(lib,writer,name,threads,large=False):
    raw=sample(lib,name)
    if large: raw=raw.translate(bytes(i & 15 for i in range(256)))
    n=len(raw)
    wide=n+lib.wide_extra()
    digest=SHA(raw)
    restored=C.create_string_buffer(n+16)
    data=C.create_string_buffer(wide+16)
    def encode(pct,cap,fail=0):
        C.memset(data,0xcb,wide+16)
        z=lib.cap_encode(raw,n,data,cap,threads,pct,fail)
        peak=lib.stage_peak()
        assert z==-3 or 0<z<=cap
        assert data[cap:cap+16]==b'\xcb'*16
        body=data[:z] if z>0 else b''
        if body:
            C.memset(restored,0xef,n+16)
            assert lib.kolmo_bwt_decompress(body,z,restored,n,threads)==0
            assert restored[:n]==raw and restored[n:]==b'\xef'*16
        writer.writerow([name+('/low4' if large else ''),digest,threads,pct,cap,fail,z,
                         body[0]&3 if body else '',SHA(body) if body else '',peak,6*n+8*MIB])
        return body,peak

    adaptive,full_peak=encode(0,wide)
    assert adaptive and adaptive[0]&3==2
    if large:
        assert adaptive[0]&4==0
        assert full_peak>=floor(lib,n,threads)>6*n+8*MIB
        return
    static,_=encode(-1,wide)
    assert static and static[0]&3==1
    switch,_=encode(1,wide)
    assert switch==static
    assert encode(1,wide,1)[0]==adaptive
    a,b=len(adaptive),len(static)
    for cap in sorted({a-1,a,b-1,b,n+1088,wide-1}):
        v,h=encode(0,cap)
        assert v==(adaptive if cap>=a else b'')
        if cap==n+1088 or cap==wide-1: assert h==full_peak+n+64
        v,_=encode(1,cap)
        assert v==(b'' if cap<a else adaptive if cap<b else static)
    return SHA(adaptive),SHA(static),a,b


def floor(lib,n,t):
    k=min(lib.kolmo_qlfc_num_blocks(n),n//(4*MIB))
    assert k>1
    return 4*n+4+n+64*k+min(t,k)*(lib.model_size()+(n+k-1)//k)


def main():
    if not __debug__: raise SystemExit('requires Python assertions')
    with TemporaryDirectory() as d:
        lib=prepare(Path(d))
        writer=csv.writer(sys.stdout,lineterminator='\n')
        writer.writerow('spec,raw_sha256,T,static_pct,cap,fail_retry,rc,coder,frame_sha256,stage_peak,codec_estimate'.split(','))
        for name,sizes in [('lzp:65549:34',(64666,65234)),('runs:16397:118',(140,138))]:
            baseline=probe(lib,writer,name,1)
            assert baseline[2:]==sizes
            for t in [4,10]: assert probe(lib,writer,name,t)==baseline
        probe(lib,writer,'random:16777216:81',10,True)
        print('model',lib.model_size(),'32 MiB no-LZP T10 stage floor',floor(lib,32*MIB,10),file=sys.stderr)


if __name__=='__main__': main()
