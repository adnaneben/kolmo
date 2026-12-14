"""Stage SHA-checked local review files by name, with no input content in Git."""
from pathlib import Path
import csv
import sys
from screen import here, digest
target=Path('build/inputs')
target.mkdir(parents=True,exist_ok=True)
manifest=Path(sys.argv[1])
root=Path(sys.argv[2])
found={}
with manifest.open() as src:
    for row in csv.DictReader(src):
        found[row['sha256']]=Path(row['path'])
for f in root.glob('*.gif'):
    found[digest(f.read_bytes())]=f
found[digest(Path('build/motion-control.gif').read_bytes())]=Path('build/motion-control.gif')
for name in ('inputs.csv','validation-inputs.csv'):
    for row in csv.DictReader((here/name).open()):
        source=found[row['sha256']]
        path=target/row['input']
        path.parent.mkdir(exist_ok=True,parents=True)
        if not path.exists():
            path.symlink_to(source.resolve())
        assert digest(path.read_bytes())==row['sha256'],path
