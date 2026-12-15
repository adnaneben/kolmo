"""Private V0/V1. No invocation of the shipping encoder or any clock."""
# SPDX-License-Identifier: Apache-2.0
from hashlib import blake2s, sha256
import json
import re
from pathlib import Path
import struct
import subprocess
import sys
import traceback

from cases import CLIPS, clip
from stock import sha, emit, ENV, PINS, H, control
sys.path.insert(0,str(H/"b"))
import ref as hb

HEADER = struct.Struct("<4sIIIII32s32s16sB")
LIMIT = 1 << 20
assert HEADER.size == 105


def unpack(layout, extended):
    """Independent scalar inverse. Restrict the subset to canonical generated headers."""
    p = int.from_bytes(layout[:4],"little")
    text = layout[4:4+p]
    first, sep, markers = text.partition(b"\n")
    tokens = re.fullmatch(rb"YUV4MPEG2 W([0-9]{1,3}) H([0-9]{1,3}) F25:1 Ip A1:1 Cmono", first)
    assert sep and tokens
    width,height = map(int,tokens.groups())
    count = markers.count(b"FRAME\n")
    assert 1 <= width <= 256 and 1 <= height <= 128 and 1 <= count <= 24
    assert markers == b"FRAME\n"*count
    strips = (height+15)//16
    begin = 4+p
    data = begin+strips*count
    flags = layout[begin:data]
    assert len(layout)==data+count*width*height
    out = bytearray(first+sep)
    last = []
    def signed(x):
        return (x+128)%256-128
    def median(x,y,z):
        return sorted((x,y,x+y-z))[1]
    for f in range(count):
        cur = []
        for y in range(height):
            mode = flags[f*strips+y//16]
            assert mode <= (0 if not f else 8 if extended else 2)
            for x in range(width):
                i = y*width+x
                if mode >= 3:
                    offset = (-1,1,-2,2,-4,4)[mode-3]
                    pred = last[i-x+min(width-1,max(0,x+offset))]
                elif mode == 1:
                    pred = last[i]
                else:
                    def point(j):
                        return signed(cur[j]-last[j]) if mode == 2 else cur[j]
                    left = point(i-1) if x else point(i-width) if y else 0
                    up = point(i-width) if y else left
                    diag = point(i-1-width) if x and y else up
                    pred = median(left,up,diag) + (last[i] if mode == 2 else 0)
                z = layout[data]
                data += 1
                cur.append((pred+((z>>1)^-(z&1)))%256)
        out += b"FRAME\n" + bytes(cur)
        last = cur
    assert data == len(layout)
    return bytes(out), flags


def invoke(d, op, data, cap=LIMIT, fail=False, sanitize=False):
    env = dict(ENV, ASAN_OPTIONS="detect_leaks=0", UBSAN_OPTIONS="halt_on_error=1")
    cmd = [str(d/("checked" if sanitize else "residual")), op, str(cap)]
    res = subprocess.run(cmd, input=data, capture_output=True, env=env)
    if op=="hb1" and res.returncode==3 and not fail:
        assert not res.stdout and not res.stderr
        return None
    assert res.returncode == (3 if fail else 0), (op, res.returncode, res.stderr[:300])
    assert not res.stderr and (not res.stdout if fail else 0<len(res.stdout)<=cap), res.stderr[:300]
    return res.stdout


def envelope(src, layout, arm, coded):
    payload = coded or src
    args = (b"V4I1",len(src),arm,len(layout) if coded else 0,len(payload),97,
            sha256(src).digest(),sha256(payload).digest())
    tag = int(bool(coded))
    chk = blake2s(HEADER.pack(*args,bytes(16),tag),digest_size=16).digest()
    return HEADER.pack(*args,chk,tag)+payload


def restore(d, packet, reference):
    assert HEADER.size < len(packet) <= LIMIT+HEADER.size
    *args,chk,tag = HEADER.unpack_from(packet)
    magic,n,arm,tn,pn,width,original,encoded = args
    assert magic == b"V4I1" and width==97 and arm in (0,1) and tag in (0,1)
    assert 0<n<=LIMIT and pn==len(packet)-HEADER.size and 0<=tn<=LIMIT
    assert blake2s(HEADER.pack(*args,bytes(16),tag),digest_size=16).digest()==chk
    body = packet[HEADER.size:]
    assert sha256(body).digest()==encoded
    if tag:
        assert tn>=n and len(packet)<n
        if reference:
            layout = hb.decode(body,tn)
            src = unpack(layout,arm)[0]
        else:
            layout = invoke(d,"unhb1",body,tn)
            src = invoke(d,f"d{arm}",layout,n)
    else:
        assert pn==n and not tn
        src = body
    assert len(src)==n and sha256(src).digest()==original and src.startswith(b"YUV4MPEG2 W97 ")
    return src


def flip(data, index):
    b = bytearray(data)
    b[index] ^= 255
    return bytes(b)


def trial(s,d,c,arm):
    src = clip(c)
    n = len(src)
    e, inv = f"e{arm}", f"d{arm}"
    layout = invoke(d,e,src)
    tn = len(layout)
    assert tn==n+4+36
    py, flags = unpack(layout,arm)
    assert py==src and invoke(d,inv,layout,n)==src
    assert invoke(d,e,src,tn,sanitize=True)==layout
    assert invoke(d,inv,layout,n,sanitize=True)==src
    invoke(d,e,src,tn-1,fail=True,sanitize=True)
    invoke(d,inv,layout,n-1,fail=True,sanitize=True)
    first = 4+int.from_bytes(layout[:4],"little")
    negatives = ((e,src[:-1]),(e,src+b"\0"),(e,flip(src,0)),
                 (inv,layout[:-1]),(inv,layout+b"\0"),(inv,flip(layout,0)),
                 (inv,flip(layout,first)),(inv,flip(layout,first+4)),
                 (inv,flip(layout,first-2)))
    for op,bad in negatives:
        invoke(d,op,bad,fail=True,sanitize=True)
    coded = invoke(d,"hb1",layout)
    if coded is not None:
        assert hb.decode(coded,tn)==layout
        assert invoke(d,"unhb1",coded,tn)==layout
    use = coded is not None and len(coded)+HEADER.size < n
    packet = envelope(src,layout,arm,coded if use else None)
    assert restore(d,packet,False)==src and restore(d,packet,True)==src
    negatives2 = [packet[:-1],packet+b"\0",flip(packet,0),flip(packet,8),
                  flip(packet,104),flip(packet,len(packet)-1)]
    for bad in negatives2:
        try:
            restore(d,bad,True)
        except AssertionError:
            continue
        raise ValueError("accepted corrupt packet")
    readers = {}
    for pin in PINS:
        rc,out = control.decode(s,pin,packet,n,1)
        assert rc < 0 and not out
        readers[pin] = rc
    return dict(id=f"{c}-V{arm}",kind=c,arm=arm,n=n,source=sha(src),tn=tn,
                layout=sha(layout),flags=list(flags),payload=len(coded) if coded else 0,
                body_sha=sha(coded) if coded else None,
                fallback=not use,wire=sha(packet),size=len(packet),restored=sha(py),
                readers=readers,checked=True,negative_layout=len(negatives)+2,
                negative_packet=len(negatives2),scored=8*51*97*(9 if arm else 3))


def run(s,d):
    file = d/"video.jsonl"
    prior = {json.loads(x)["id"] for x in file.read_text().splitlines()} if file.exists() else set()
    for c in CLIPS:
        for arm in range(2):
            key = f"{c}-V{arm}"
            if key in prior:
                continue
            try:
                row = trial(s,d,c,arm)
            except Exception:
                emit(d/"attempts.jsonl",dict(id=key,error=traceback.format_exc()))
                raise
            emit(file,row)
            print(key,row["size"],sum(x>=3 for x in row["flags"]),flush=True)


if __name__=="__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    run(*(Path(a).resolve() for a in sys.argv[1:]))
