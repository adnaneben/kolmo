"""Scalar shape and arithmetic inverse for selected private GA payloads.
The caller handles the outer frame checksum and admission limits.
"""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/a/inverse.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from bisect import bisect_right

def signed(q):
    return q//2 if q%2==0 else -q//2

def unrange(body,mode,w,c,m):
    assert mode in (1,2) and 4<=len(body)<=m
    # Use a half-open interval, sparse integer-key state, and absolute
    # offset within that interval instead of the encoder's two endpoints.
    counts={}
    hist={}
    low=0
    size=1<<32
    off=int.from_bytes(body[:4],'big')
    at=4
    plane=bytearray()
    def cat(v): return bisect_right([1,5,16],v)
    for j in range(m):
        x=j%w
        chan=x%c
        left=plane[j-c] if x>=c else 0
        up=plane[j-w] if j>=w else 0
        prior=plane[-1] if chan else 0
        if mode==1:
            context=16*(chan+int(chan==2 and prior>=5))+cat(up)+4*cat(left)
        else:
            corner=plane[j-w-c] if j>=w and x>=c else 0
            key=(left+up*257+corner*65791+prior*16777619+chan*1237)&0xffffffff
            key=((key^(key>>13))*0x85ebca6b)&0xffffffff
            key=(key^(key>>16))%32768
            forecast,streak=hist.get(key,(0,0))
            context=16*streak+4*cat(left|up)+cat(forecast)
        p=1
        for _ in range(8):
            acc=counts.setdefault(p,[0,0])
            local=counts.setdefault((context,p),[0,0])
            den=2+acc[0]+acc[1]
            before=local[0]*den + 16*(1+acc[0])
            split=max(1,min(size-1,size*before//((16+local[0]+local[1])*den)))
            bit=int(off>=split)
            if bit:
                off-=split
                low+=split
                size-=split
            else:
                size=split
            for row in (acc,local):
                row[bit]+=1
                if sum(row)==4096:
                    row[:]=[(v+1)//2 for v in row]
            p=p*2+bit
            while (low>>24)==((low+size-1)>>24):
                low=low*256%(1<<32)
                size*=256
                off=off*256+body[at]
                at+=1
        if mode==1:
            val=(signed(p-256)+signed(prior)+128)%256-128
            residual=val*2 if val>=0 else -2*val-1
        else:
            residual=(p-256)^forecast
            hist[key]=(residual,min(streak+1,3) if forecast==residual else 1)
        plane.append(residual)
    assert at==len(body) and off==0
    return plane

def restore(graph):
    assert graph[:7]==b'GA\x01\x06\x01\x00\x02'
    cursor=8
    def take(n):
        nonlocal cursor
        a,b=cursor,cursor+n
        assert b<=len(graph)
        cursor=b
        return graph[a:b]
    def uv():
        v=0
        for s in range(0,21,7):
            b=take(1)[0]
            v+=(b&127)<<s
            if b<128:
                assert not s or b
                return v
        raise ValueError("unsupported width")
    w,c,h=uv(),take(1)[0],uv()
    assert cursor==8+graph[7] and c in (1,3) and c<=w<=8192 and w%c==0
    assert take(2)==b'\x02\x01'
    mode=take(1)[0]
    m,z=uv(),uv()
    assert h+m<=1<<20 and h<=8192 and m%w==0 and m>=4*w and 4<=z<=m
    body=take(z)
    assert take(2)==b'\x02\x00' and uv()==uv()==h
    head=take(h)
    assert cursor==len(graph)
    plane=unrange(body,mode,w,c,m)
    for i in range(m):
        x=i%w
        if i<w:
            q=plane[i-c] if x>=c else 0
        elif x<c:
            q=plane[i-w]
        else:
            a,b=plane[i-c],plane[i-w]
            q=sorted((a,b,a+b-plane[i-c-w]))[1]
        plane[i]=(q+signed(plane[i]))%256
    return head+plane
