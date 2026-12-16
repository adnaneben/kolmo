"""Independent half-open arithmetic writer and exhaustive tiny TC1 parses."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/b/oracle.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from collections import defaultdict
from data import tiny

class Arithmetic:
    def __init__(self,mode):
        self.floor=0
        self.stop=2**32
        self.out=bytearray([0xd0+mode])
        self.frequencies=defaultdict(lambda:[0,0])
        self.decisions=0

    def send(self,value,key,parent=None):
        self.decisions+=1
        a,b=self.frequencies[key]
        if parent is None:
            p,q=a+1,a+b+2
            keys=(key,)
        else:
            c,d=self.frequencies[parent]
            p,q=(c+d+2)*a+4*(c+1),(c+d+2)*(a+b+4)
            keys=(key,parent)
        offset,unused=divmod(p*(self.stop-self.floor),q)
        divider=max(self.floor+1,min(self.floor+offset,self.stop-1))
        if value:
            self.floor=divider
        else:
            self.stop=divider
        for name in keys:
            f=self.frequencies[name]
            f[value]+=1
            if sum(f)>=1024:
                self.frequencies[name]=[(v+1)//2 for v in f]
        while self.floor>>24 == (self.stop-1)>>24:
            b=self.floor>>24
            self.out.append(b)
            self.floor=(self.floor-(b<<24))*256
            self.stop=(self.stop-(b<<24))*256
        assert 0<=self.floor<self.stop<=2**32

def candidates(x):
    # The source and the key at a position do not depend on the parse.
    # The counters and interval do. Avoid merging states by position.
    context={}
    delta=[(b-a)%256 for a,b in zip(x,x[1:])]
    for i in range(len(x)):
        j=None
        if i>=3:
            pair=tuple(delta[i-3:i-1])
            j=context.get(pair)
            context[pair]=i
        if j is None:
            yield None,0
        else:
            yield j,(x[i-1]-x[j-1])%256

def longest(x,i,j,s):
    if j is None:
        return 0
    r=0
    while r<min(65535,len(x)-i) and (x[i+r]-x[j+r])%256==s:
        r+=1
    return r

def paths(x,offers,position=0):
    if position==len(x):
        yield ()
        return
    for size in range(longest(x,position,*offers[position])+1):
        for tail in paths(x,offers,position+max(1,size)):
            yield (size,)+tail

def emit(x,offers,mode=1,plan=None):
    e=Arithmetic(mode)
    i=copied=shifted=hits=tok=0
    prev=0
    while i<len(x):
        j,s=offers[i]
        match=j is not None
        size=0
        if match and mode:
            extent=longest(x,i,j,s)
            size=extent if plan is None else plan[tok]
            assert 0<=size<=extent
            e.send(int(size>0),('F',prev,s>0,i-j<=16))
        elif plan is not None:
            assert plan[tok]==0
        if size:
            bits=bin(size)[3:]
            for depth in range(len(bits)+1):
                e.send(int(depth<len(bits)),('G',s>0,depth))
            for index,digit in enumerate(bits):
                e.send(int(digit),('T',len(bits),index))
            copied+=size
            shifted+=size*(s>0)
            hits+=1
        else:
            prediction=(x[j]+s)%256 if match else 0
            node=1
            for digit in format(x[i]^prediction,'08b'):
                e.send(int(digit),('L',match,x[i-1] if i else 0,node),('G0',match,node))
                node=2*node+int(digit)
        i+=max(1,size)
        prev=int(size>0)
        tok+=1
    assert i==len(x) and (plan is None or len(plan)==tok)
    return bytes(e.out)+e.floor.to_bytes(4,'big'),dict(bits=e.decisions,copied=copied,shifted=shifted,hits=hits)

def solve():
    import hashlib
    for name,x in tiny():
        offers=list(candidates(x))
        greedy,_=emit(x,offers)
        lengths=[(len(emit(x,offers,plan=plan)[0]),plan) for plan in paths(x,offers)]
        m,path=min(lengths)
        yield dict(id=name,n=len(x),plans=len(lengths),minimum=m,greedy=len(greedy),
                   regret=len(greedy)-m,path=path,wire=hashlib.sha256(greedy).hexdigest())
