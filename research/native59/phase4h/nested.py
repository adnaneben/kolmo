"""Check every distinct inner video block independently against matched stock layout."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4h/nested.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import json
from pathlib import Path
import sys
from system import control, invoke, panel, reference, sha


def layout(f):
    assert f[:4] in (b'K4N1',b'CZN1')
    return control.layout(b'CZN1'+f[4:],int.from_bytes(f[12:20],'little'))


def audit(d,a):
    rows=[json.loads(f.read_text()) for f in d.glob('y4m.*.product')]
    x=panel.generate('y4m')[1]
    cases=[r for r in rows if r['route']=='VIDEO/PDF/t0' and r['arm'] in ('P','T')]
    assert len(cases)==9 and {r['key'] for r in cases}=={'y4m'}
    for level in [9,8]:
        chosen=[r for r in cases if r['level']==level]
        assert len({r['wire'] for r in chosen})==1
        z,_=invoke(a/'M/opt/clean',x,len(x),level,1,True)
        assert sha(z)==chosen[0]['wire']
        child=z[layout(z)['blocks'][0]['coded_offset']:]
        blocks=layout(child)['blocks']
        assert len(blocks)==1
        b=blocks[0]
        assert b['codec']==50 and b['tflag']==0
        reference(a,b,child)
        o=(d/f'y4m.M.{level}.1.0.bin').read_bytes()
        inner=o[layout(o)['blocks'][0]['coded_offset']:]
        stock=layout(inner)['blocks'][0]
        assert stock['codec']==18 and stock['tflag']==0 and b['transformed']==stock['transformed']
        for pin in ('CM','CR','C0'):
            rc,y=control.decode(a,pin,inner[stock['coded_offset']:],stock['transformed'],1)
            assert rc==0 and sha(y)==b['intermediate_sha']
        print(json.dumps(dict(level=level,occurrences=len(chosen),outer=sha(z),inner=sha(child),
            stock_outer=sha(o),stock_inner=sha(inner),private_block=b,stock_block=stock),sort_keys=True))


if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    audit(*map(Path,sys.argv[1:]))
