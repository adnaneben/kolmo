"""Scalar DRI1 inverse written against the private format. No production imports."""
# SPDX-License-Identifier: Apache-2.0
import struct
import zlib

def check(ok):
    if not ok:
        raise ValueError('bad DRI1 stream')

def read(frame, expected, stride):
    magic, n, w, crc, coded = struct.unpack_from('<4sIIIB',frame)
    check(magic==b'DRI1' and n==expected and w==stride and 2<=w<=8192 and 4*w<=n<=1048576 and n%w==0)
    data = frame[17:]
    if coded==0:
        check(len(data)==n)
        result = data
    else:
        check(coded==1 and 4<=len(data)<n)
        # Half-open [a,b) and bit-prefix contexts constructed from bytes already read.
        a,b = 0,1<<32
        q = int.from_bytes(data[:4],'big')
        offset = 4
        history = {}
        result = bytearray()
        for i in range(n):
            neighbourhood = (min(result[-1],7) if i%w else 0,min(result[-w],7) if i>=w else 0)
            node = 1
            for _ in range(8):
                overall = history.setdefault(node,[0,0])
                nearby = history.setdefault((neighbourhood,node),[0,0])
                weight = sum(overall)+2
                numerator = 8*(overall[0]+1)+weight*nearby[0]
                denominator = (8+sum(nearby))*weight
                pivot = min(b-1,max(a+1,a+(b-a)*numerator//denominator))
                flag = int(q>=pivot)
                if flag:
                    a = pivot
                else:
                    b = pivot
                for freq in (nearby,overall):
                    freq[flag]+=1
                    if sum(freq)==4096:
                        freq[:]=[(z+1)//2 for z in freq]
                node = (node<<1)|flag
                while (a>>24)==((b-1)>>24):
                    check(offset<len(data))
                    shift = a&0xff000000
                    a,b = (a-shift)*256,(b-shift)*256
                    q = (q-shift)*256+data[offset]
                    offset+=1
            result.append(node&255)
        check(offset==len(data) and a==q)
    check(zlib.crc32(result)==crc)
    return bytes(result)

def med(p,w,inverse=False):
    """Scalar MED and inverse. A final partial row is not a legal input."""
    check(len(p)%w==0)
    out=bytearray()
    samples = out if inverse else p
    for i,v in enumerate(p):
        a = samples[i-1] if i%w else 0
        b = samples[i-w] if i>=w else 0
        u = sorted((a,b,a+b-samples[i-w-1]))[1] if i>=w and i%w else a+b
        if inverse:
            out.append((u+((v>>1)^-(v&1)))&255)
        else:
            d = ((v-u+128)&255)-128
            out.append((d<<1)^(d>>7))
    return bytes(out)
