"""Catalog the pinned format, registry, source references, mirrors and historical tools."""
# SPDX-License-Identifier: Apache-2.0
from collections import defaultdict
import csv
import json
from pathlib import Path
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent
H = HERE.parents[2] / 'phase4h' / 'a'
sys.path.insert(0, str(H))
from build import PINS


def git(*argv):
    return subprocess.check_output(['git', *argv]).decode()


def expect(ok, reason):
    if not ok:
        raise ValueError(reason)


def inspect(k, pin):
    root = 'https://github.com/adnaneben/kolmo/blob/' + pin + '/'
    paths = {p:meta.split()[2] for row in git('ls-tree','-r',pin,'--','src','bindings',
        'NOTICE','RELEASING.md','packaging/homebrew/kolmo.rb','FORMAT.md','VERSION',
        '.github/workflows/wheels.yml','.github/workflows/release.yml').splitlines()
        for meta, p in (row.split('\t'),)}
    src = {p:s for p,s in paths.items() if p.startswith('src/') and
           (not p.startswith('src/experimental/') or p.startswith('src/experimental/frontier_'))}
    mirrors = {}
    for name in ('python','rust'):
        prefix = 'bindings/'+name+'/native/'
        mirror = {p[len(prefix):]:sha for p,sha in paths.items() if p.startswith(prefix)}
        delta = [p for p in sorted(set(src)|set(mirror)) if src.get(p)!=mirror.get(p)]
        mirrors[name] = {'files':len(mirror),'delta':delta}
    def read(file):
        return git('show', pin+':'+file)
    registry = read('src/codecs/codec.c')
    ids = dict(re.findall(r'\b(C_[A-Z0-9]+)\s*=\s*(\d+)', read('src/codecs/codec.h')))
    wires = {int(ids[t]):(t,fn) for t,fn in re.findall(r'\[(C_\w+)\] = &(codec_\w+)',registry)}
    table = {}
    fmt = read('FORMAT.md').splitlines()
    for lineno,line in enumerate(fmt,1):
        if line == '### 8.2 Other identifiers':
            break
        if lineno < fmt.index('### 8.1 Block and leaf codecs')+1:
            continue
        fields = [v.strip() for v in line.split('|')]
        if len(fields)==7 and fields[1].isdigit():
            table[int(fields[1])] = [lineno,*fields[2:5]]
    expect(table.keys()==wires.keys() and len(table)==(27 if k=='M' else 21), (k,'registry'))
    code = ('src/codecs','src/core','src/transforms','src/plan','src/api','src/kolmo.h','src/cli','src/algo')
    # Record each matching source token with path and line. These are cross-references,
    # not call counts. Generic role dispatch does not always spell a C_* token.
    pattern = r'\b(?:C_[A-Z0-9]+|R_[A-Z0-9]+|T_[A-Z0-9]+|KG_(?:FIELDS|DECIMAL|CONCAT|INT|FLOAT|IMG8|DEC64)|KOLMO_T_[A-Z_]+)\b'
    text = git('grep','-n','-E','(C_|R_|T_|KG_|KOLMO_T_|static const kolmo_codec codec_)',pin,'--',*code)
    refs = defaultdict(lambda:defaultdict(set))
    handlers = {}
    for line in text.splitlines():
        _,p,ln,row = line.split(':',3)
        row = row.split('/*')[0]
        for token in re.findall(pattern,row):
            if token in ids or not token.startswith('C_'):
                refs[token][p].add(int(ln))
        match = re.search(r'static const kolmo_codec (codec_\w+) = \{ (C_\w+), "[^"]+", (.+) \};',row)
        if match:
            handlers[match[1]] = [match[2],p,int(ln),match[3].split(', ')]
    rows = []
    for i in sorted(table):
        lineno, name, role, status = table[i]
        enum, symbol = wires[i]
        token, file, n, fns = handlers[symbol]
        expect(token==enum and len(fns)==4,(i,symbol))
        enabled = status != 'read only'
        rows.append(dict(pin=k,id=i,name=name.split()[0],wire_role=role,documented=status,
                         top_writer=int(enabled and role!='leaf'),leaf_writer=int(enabled and 'leaf' in role),
                         registry=enum,bound=fns[0],compress=fns[1],decompress=fns[2],mem_needed=fns[3],
                         definition=root+file+'#L'+str(n),format=root+'FORMAT.md#L'+str(lineno)))
    expect(sum(r['top_writer'] for r in rows)==(20 if k=='M' else 14),(k,'writers'))
    expect(sum(r['leaf_writer'] for r in rows)==11,(k,'leaves'))
    opt = dict(re.findall(r'^#define (KOLMO_T_\w+) (\d+)', read('src/kolmo.h'), flags=re.M))
    plans = dict(re.findall(r'\b(T_\w+) = (\d+)',read('src/transforms/common.h')))
    history = [p for p in paths if p.startswith('src/algo/sais/') or p in
        ('src/algo/lzp.c','src/algo/qlfc.c','src/algo/qlfc_model.h','src/algo/qlfc_tables.h',
         'src/algo/rangecoder.h','src/codecs/bwt.c','src/codecs/bwt_stream.c')]
    tokens = {token:{p:sorted(nn) for p,nn in files.items()}
              for token,files in refs.items()
              if token in {x[0] for x in wires.values()} | set(opt) | set(plans) or
              token.startswith('KG_') or token in ['R_SPEED','R_SPEEDHC','R_LZH','R_ECO','R_LZMA','R_HUF']}
    files = ('bindings/python/MANIFEST.in','bindings/python/setup.py','bindings/rust/Cargo.toml',
             'bindings/rust/build.rs','packaging/homebrew/kolmo.rb','NOTICE','RELEASING.md',
             '.github/workflows/wheels.yml','.github/workflows/release.yml')
    return rows, dict(commit=pin, version=read('VERSION').strip(), root=root,
                      mirrors=mirrors, core_count=len(src), options=opt, plans=plans, tokens=tokens,
                      recipe_blobs={p:paths.get(p) for p in files},
                      tracked_legacy={p:paths[p] for p in history},formula=[
                          x.strip() for x in read('packaging/homebrew/kolmo.rb').splitlines()
                          if x.strip().startswith(('url ', 'sha256 '))])


def emit(out):
    mapping, combined = {}, []
    for key, pin in PINS.items():
        rows, data = inspect(key,pin)
        mapping[key] = data
        combined.extend(rows)
        print(key,len(rows),data['core_count'],data['mirrors'])
    with (out/'registry.csv').open('w', newline='') as f:
        wr = csv.DictWriter(f,list(combined[0]),lineterminator='\n')
        wr.writeheader()
        wr.writerows(combined)
    (out/'sources.json').write_text(json.dumps(mapping,separators=(',',':'),sort_keys=True)+'\n')


if __name__ == '__main__':
    emit(Path(sys.argv[1]))
