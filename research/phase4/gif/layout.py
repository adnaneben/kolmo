"""Deterministic GIF controls with odd heights and a four-frame animation."""
import ast
import csv
import random
import struct
import sys
from pathlib import Path
from screen import run, digest, here

# Reuse only the repository's GIF LZW generator, without launching the CLI suite.
src = Path("tests/test_srb.py").read_text()
lzw_node = next(node for node in ast.parse(src).body if isinstance(node, ast.FunctionDef) and node.name=="lzw")
exec(compile(ast.Module(body=[lzw_node],type_ignores=[]),"lzw","exec"))
out = csv.writer(sys.stdout,lineterminator='\n')
out.writerow(['input','sha256','rebuilt','order','rank','local_pairs_or_tiles','motion_variants','exact_and_cap'])
def check(path,name,order,rank,motion):
    r = run("build/check-layout",[path],cli=False)
    if r.returncode:
        raise RuntimeError((name,r.returncode,r.stderr))
    fields = list(map(int,r.stdout.split(b',')))
    assert fields[1:3]==[order,rank] and fields[4]==motion,(name,fields)
    if motion: assert fields[3]>0
    out.writerow([name,digest(path.read_bytes()),*fields,1])

def fixture(colors,duplicate,interlace,local,sub,height):
    w=128
    bits=colors.bit_length()-1
    rng=random.Random(58)
    rgb=bytes([59,60,61])*colors if duplicate else rng.randbytes(3*colors)
    raw=bytes(b & (colors-1) for b in rng.randbytes(w*height))
    rows=([y for start,step in ((0,8),(4,8),(2,4),(1,2)) for y in range(start,height,step)]
          if interlace else range(height))
    data=lzw(b''.join(raw[y*w:(y+1)*w] for y in rows),max(2,bits),False,0)
    return (b'GIF89a'+struct.pack('<HHBBB',w,height,0x80|(bits-1),0,0)+rgb+
            b','+struct.pack('<HHHHB',0,0,w,height,64*interlace | ((0x80|(bits-1)) if local else 0))+
            (rgb if local else b'')+bytes([max(2,bits)])+
            b''.join(bytes([len(data[i:i+sub])])+data[i:i+sub] for i in range(0,len(data),sub))+b'\0;')

path=Path('build/valid.gif')
for colors in (2,4,16,128,256):
    for dup in (0,1):
        for interlace,local,sub in ((1,0,255),(1,0,127),(1,1,255),(0,0,255)):
            path.write_bytes(fixture(colors,dup,interlace,local,sub,33))
            check(path,f'{colors}-{dup}-{interlace}-{local}-{sub}',interlace,interlace*(1-local),0)
check(Path('build/inputs/motion-control.gif'),'motion-control.gif',0,0,50)
