"""Materialise exposed development files from the integration tree."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4cdef/inputs.py: refusing python -O; its checks are assert statements')
import csv, hashlib, subprocess
from pathlib import Path

here = Path(__file__).resolve().parent
root = here.parents[2]
out = root/'build/p4x'
inputs = out/'inputs'
main = '8e2d15029a09eebb9060f473a774c944774304c8'

def generate():
    inputs.mkdir(parents=True,exist_ok=True)
    subprocess.run(['cc','-O2','-Itests/independence',here/'generate.c',
                    'tests/independence/inputs.c','-o',out/'generate'],cwd=root,check=True)
    rows = list(csv.DictReader((here.parent/'phase4b/evidence/final.csv').open()))
    assert len(rows)==18
    for i,r in enumerate(rows):
        if r['panel']=='archive':
            b = subprocess.check_output(['git','archive','--format=tar',main,'src'],cwd=root)
        elif r['panel']=='repository':
            b = (root/r['name']).read_bytes()
        else:
            b = subprocess.check_output([out/'generate',r['name']])
        if len(b)!=int(r['n']):
            raise ValueError((r['name'],len(b),r['n']))
        (inputs/f'{i}.bin').write_bytes(b)
    return rows

if __name__=='__main__':
    generate()
