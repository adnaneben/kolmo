"""Independent scalar J1 interval reader. Integers have unbounded precision."""
# SPDX-License-Identifier: Apache-2.0


def decode(src, n, ledger=None):
    def require(b):
        if not b:
            raise ValueError("invalid J1")
    require(6 <= len(src) < n <= 2**27 and n >= 8)
    w = src[0]
    require(1 <= w <= min(n,32) and len(src) >= w+5)
    modes = src[1:1+w]
    require(max(modes)<=5 and modes[0]!=3)
    raw = sum(len(range(j,n,w)) for j,m in enumerate(modes) if m==4) + modes.count(5)
    cursor = pos = 1+w
    pos += raw
    hist = {}
    out = bytearray()
    low,high = 0,2**32
    for i in range(n):
        lane=i%w
        mode=modes[lane]
        if mode==5 and i>=w:
            out.append(out[-w])
            continue
        if mode>=4:
            require(cursor<len(src))
            out.append(src[cursor])
            cursor+=1
            continue
        a=out[i-w] if i>=w else 0
        b=out[i-2*w] if i>=2*w else 0
        change=out[-1]-out[i-1-w] if i>w else 0
        guess=(0,a,2*a-b,a+change if i>w else 0)[mode]
        symbol=1
        while symbol<256:
            ab=hist.setdefault((lane,symbol),[0,0])
            require(pos+4<=len(src))
            target=int.from_bytes(src[pos:pos+4],"big")
            require(low<=target<high)
            portion=(high-low)*(2*ab[0]+1)//(2+2*sum(ab))
            bound=low+max(1,portion)
            bit=int(target>=bound)
            if bit:
                low=bound
            else:
                high=bound
            ab[bit]+=1
            if sum(ab)>=16384:
                ab[:]=[v//2 for v in ab]
            symbol=2*symbol+bit
            while low>>24 == (high-1)>>24:
                pos+=1
                base=(low>>24)<<24
                low=(low-base)*256
                high=(high-base)*256
        out.append((guess+symbol)%256)
    require(cursor==1+w+raw and pos+4==len(src) and int.from_bytes(src[pos:],"big")==low)
    if ledger is not None:
        ledger.update(stride=8,modes=w*8,literals=raw*8,termination=32,
                      coded=(pos-1-w-raw)*8)
    return bytes(out)
