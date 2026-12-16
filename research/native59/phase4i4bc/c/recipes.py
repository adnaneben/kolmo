"""Original generated level-8 diagnostics. No disk inputs, training, external data or filenames."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import struct

KEYS = ("dot", "hocket", "rook", "ansi", "mime", "postfix", "aliases",
        "timer", "drift", "noise")
ARMS = ("18", "B", "28", "32", "24", "L1", "7", "26")
AUTO = ([(p, l, 1) for p in ("M", "R", "R0", "P") for l in (7,8,9)]
        + [(p,8,t) for p in ("M","P") for t in (4,10)]
        + [(p,8,t) for p in ("G","Q") for t in (1,4,10)])

def entropy(key):
    return hashlib.shake_256(("kolmo-4bc/planner/"+key).encode()).digest(65536)

def generate(key):
    assert key in KEYS
    r=entropy(key)
    if key=="dot":
        x=("digraph mode {\n"+"".join(
            f'  S{i%61} -> S{(i*i+3)%61} [label="byte{r[i]:02x}"];\n'
            for i in range(739))+"}\n").encode()
    elif key=="hocket":
        x="".join(f"{i//12}:{i%12}\t"+"\t".join(
            str(48+((i*(v+1))%12)) if (i+v)%3==0 else "-"
            for v in range(8))+"\n" for i in range(1200)).encode()
    elif key=="rook":
        x="".join(f"{i};{(i*239)%1889};{(i*17)%23-11};{r[i]*65537+i}\n"
                  for i in range(1889)).encode()
    elif key=="ansi":
        x="".join(f"\x1b[{i%25+1};{(i*13)%77+1}H\x1b[38;5;{r[i]}m+\x1b[0m"
                  for i in range(857)).encode()
    elif key=="mime":
        x=("Content-Type: multipart/mixed; boundary=Q91\r\n\r\n"+"".join(
           f"--Q91\r\nContent-Type: text/x-diff; name=unit-{i:03}.patch\r\n"
           f"Content-Disposition: attachment\r\n\r\n@@ -1 +1 @@\r\n-{r[i]}\r\n+{i}\r\n"
           for i in range(109))+"--Q91--\r\n").encode()
    elif key=="postfix":
        x=b"".join(b"\x81"+bytes([r[i]])+b"\x81"+bytes([i%193])+b"\x10"
                    +b"\x81\x03\x12\xff" for i in range(1871))
    elif key=="aliases":
        x="".join(f'"PROXY,ALIAS {i%7}","rack-{(i>>3)%31}",tcp,{i+4101},'
                  f'"{r[i]:02x}"\n' for i in range(911)).encode()
    elif key=="timer":
        x=b"".join(struct.pack("<IBBH",i*1009, i%24, r[i], 65535-i)
                   for i in range(1531))
    elif key=="drift":
        x=b"provision.queue::accepted="+r[:128].hex().encode()
        x=x*12+r[128:8320]+b"transmit/attached "*170
    else:
        x=r[:16373]
    assert 4096<=len(x)<65536
    return x
