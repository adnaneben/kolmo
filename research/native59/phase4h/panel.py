"""Generated development populations. No file reads, corpora, or names fed to codecs."""
# SPDX-License-Identifier: Apache-2.0
import io
import random
import struct
import tarfile
import zlib
from hashlib import sha256

# Each family has its own random stream, independent of row order.
fit = "empty one ties uniform text code x86 arm events csv tsv log xml tar floats weights gray rgb16 drift offset deflate noise crossing sparse".split()
transfer = "dna wav bitmap y4m map packets phrases dbpages".split()
edge = ["s3zeros"]  # separate memory / size-class screen


def generate(key):
    seed = int.from_bytes(sha256(("Kolmo.4H.0/" + key).encode()).digest()[:8], "little")
    r = random.Random(seed)
    pick = r.choice
    num = r.randrange

    def noise(n):
        return r.getrandbits(8*n).to_bytes(n, "little")

    def make():
        if key == "empty":
            return b""
        if key == "one":
            return b"\xff"
        if key == "ties":
            return b"cacao"*819
        if key == "uniform":
            return b"\0"*4096
        if key == "text":
            vocab = ("after a cold night the harbour was quiet boats and birds appeared on water "
                     "along river east wind an hour with three old lamps light their new way to "
                     "we found it there yesterday tom when where are you people asked he said "
                     "listen for sound of bell in city walls clouds will carry them away").split()
            return "".join(" ".join(pick(vocab) for _ in range(num(4, 18))).capitalize()
                           + pick([". ", ", ", ".\n"]) for _ in range(890)).encode()
        if key == "code":
            return "".join("int f%d(unsigned x) { return (x %s %du) & %d; }\n" %
                           (i, pick(["^", "+", ">>", "*"]), num(16), num(128)) for i in range(850)).encode()
        if key == "x86":
            return b"".join(b"\x55\x48\x89\xe5\xb8"+struct.pack("<iBi", num(120), 232,
                            num(24)*128-i*16)+b"\x5d\xc3" for i in range(4096))
        if key == "arm":
            return b"".join(struct.pack("<III", 0xd2800000 | num(2048)*32,
                            0x94000000 | ((num(64)*16-3*i) & 0x3ffffff),
                            0xd65f03c0) for i in range(4000))
        if key == "events":
            return "".join('{"seq":%d,"user":"u%d","ok":%s,"metric":%d}\n' %
                           (i, num(20), pick(["true","false"]), num(9700)) for i in range(1800)).encode()
        if key == "csv":
            return "".join("%d,%04d,%s,%d\n" % (i,num(1000),pick("ABC"),i//17)
                           for i in range(4201)).encode()
        if key == "tsv":
            return "".join("%s\t%d\t%s\n" % (pick(["api","web","svc"]),num(120),noise(6).hex())
                           for _ in range(1300)).encode()
        if key == "log":
            return "".join("12:%02d:%02d worker %d %-8s at %03d\n" %
                           (i//60,i%60,num(6),pick(["commit","wait","open"]),num(200))
                           for i in range(2100)).encode()
        if key == "xml":
            return ("<catalog>\n" + "".join('<entry price="%d">%s</entry>\n' %
                    (num(1200),pick(["pear","apple","plum","fig"])) for _ in range(1850))
                    + "</catalog>\n").encode()
        if key == "tar":
            f = io.BytesIO()
            with tarfile.open(fileobj=f, mode="w", format=tarfile.USTAR_FORMAT) as t:
                for j in range(51):
                    item = tarfile.TarInfo("bundle/%02d.ini" % j)
                    body = "".join("setting_%d=%x\n" % (i, num(500)) for i in range(96)).encode()
                    item.size = len(body)
                    t.addfile(item, io.BytesIO(body))
            return f.getvalue()
        if key == "floats":
            return b"".join(struct.pack("<f", i/8192 + num(8)/1024) for i in range(16384))
        if key == "weights":
            return b"".join(struct.pack("<H", (num(2)<<15) | (num(117,128)<<7) | num(128))
                            for _ in range(32768))
        if key == "gray":
            return b"P5\n256 256\n255\n" + bytes((i+i//256+num(4))%256 for i in range(65536))
        if key == "rgb16":
            return b"P6\n112 96\n65535\n"+b"".join(struct.pack(">HHH", i*3, i%112*321, i+num(16))
                                                     for i in range(112*96))
        if key == "drift":
            return b" "*11711 + noise(26000) + bytes(num(8) for _ in range(34017)) + b"ab."*5000
        if key == "offset":
            y = noise(65537)
            return y + noise(701) + y + noise(3011)
        if key == "deflate":
            return zlib.compress(bytes(num(43) for _ in range(33911)), 6)
        if key == "noise":
            return noise(65535)
        if key == "crossing":
            return b"".join(bytes([i//257%256]) + noise(3) + bytes(12)
                            for i in range(65536)) + b"!"
        if key == "sparse":
            return b"".join(noise(2) + b"\0"*num(150) for _ in range(1220))
        # Transfer families use different semantics, generators and source streams.
        if key == "dna":
            s = bytes(pick(b"ATGCAATT") for _ in range(377))
            return b"".join(s[i:]+s[:i]+bytes(pick(b"ACTGN") for _ in range(193))
                            for i in range(121))
        if key == "wav":
            v = 0
            y = bytearray()
            for i in range(17237):
                v = min(32000,max(-32000,v+num(-65,66)))
                y.extend(struct.pack("<hh",v,v+num(-3,4)))
            return b"RIFF"+struct.pack("<I",36+len(y))+b"WAVEfmt "+struct.pack(
                "<IHHIIHH",16,1,2,48000,192000,4,16)+b"data"+struct.pack("<I",len(y))+y
        if key == "bitmap":
            return b"P4\n1024 512\n"+bytes(255 if ((i%128)**2+(i//128)**2)%827<357
                                           else 0 for i in range(65536))
        if key == "y4m":
            return b"YUV4MPEG2 W96 H64 F25:1 Ip A1:1 C420jpeg\n"+b"".join(
                b"FRAME\n"+bytes(190 if (i%96-j)%96<12 else 33+num(3)
                                  for i in range(6144))+b"\x80"*3072 for j in range(10))
        if key == "map":
            return b"".join(struct.pack(">ii", 10000000+(i//211)**2+num(4),
                            -30040050+i*27+num(4)) for i in range(8133))
        if key == "packets":
            return b"".join(b"\x81\x00"+noise(6)+struct.pack(">HI", i, i*40)+
                            bytes([num(8)])*num(3,61)+noise(num(8,97)) for i in range(903))
        if key == "phrases":
            stems = [noise(num(3,14)).hex() for _ in range(310)]
            return " ".join(stems[int(r.random()**3*310)] for _ in range(4203)).encode()
        if key == "dbpages":
            return b"".join(struct.pack("<II", i*13,i+17)+noise(i*11)+bytes(4088-i*11)
                            for i in range(37))
        if key == "s3zeros":
            return bytes(67108865)
        raise KeyError(key)
    return seed, make()
