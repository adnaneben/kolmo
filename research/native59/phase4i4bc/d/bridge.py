"""Verify the original exports, copy M to scratch, build a gated SRB overlay."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/d/bridge.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import csv
from hashlib import sha256
import json
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
from panel import HERE, ROOT

PREV = HERE.parents[1]/'phase4i'
sys.path.insert(0,str(PREV.parent/'phase4h/a'))
from build import ENV, FLAGS, PINS

def sha(f):
    return sha256(f.read_bytes()).hexdigest()

def git(*args):
    return subprocess.check_output(['git',*args], cwd=ROOT, env=ENV)

def inventory():
    # Reconcile two distinct earlier source inventories to each pinned registry.
    with (PREV/'checks/a/registry.csv').open() as f:
        bykey={(r['pin'],r['id']):r for r in csv.DictReader(f)}
    with (PREV/'c/inventory/codecs.csv').open() as f:
        inv={(r['baseline'],r['id']):r for r in csv.DictReader(f)}
    assert len(bykey)==69 and bykey.keys()==inv.keys()
    history=json.loads((PREV.parent/'phase4g/lineage.json').read_text())
    result={'registries':{},'claude':{},'main_files_checked':len(history['file_history'])}
    for k,pin in PINS.items():
        defs=git('show',pin+':src/codecs/codec.h').decode()
        table=git('show',pin+':src/codecs/codec.c').decode()
        roles=dict(re.findall(r'\[(C_\w+)\] = &(\w+)',table))
        ids=dict(re.findall(r'\b(C_\w+) = (\d+)',defs))
        rows=[]
        for name,fn in roles.items():
            key=(k,ids[name])
            a,b=bykey[key],inv[key]
            assert a['registry']==name and a['name']==b['name'] and pin==b['commit']
            rows.append([int(a['id']),name,fn,a['wire_role'],b['availability'],b['family']])
        assert len(rows)==sum(p==k for p,_ in inv)
        result['registries'][k]={'pin':pin,'tree':git('rev-parse',pin+':src').decode().strip(),
                                 'ids':sorted(rows)}
    main=PINS['M']
    for k,r in history['routes'].items():
        path=r['focal']
        refs=[r['original'],r['landed'],main]
        # Some clones do not carry the pre-integration PRs. Always verify M.
        seen=[]
        for ref,expected in zip(refs,r['focal_blobs'],strict=True):
            op=subprocess.run(['git','rev-parse','--verify','--quiet',ref+':'+path],
                              cwd=ROOT, env=ENV,capture_output=True)
            digest=op.stdout.decode().strip()
            if digest: assert digest==expected,(k,path,ref,expected,digest)
            else: assert ref!=main
            seen.append(digest or None)
        result['claude'][k]=dict(path=path,refs=refs,verified_blobs=seen)
    files=history['file_history']
    hashes=git('rev-parse',*(main+':'+path for path in files)).decode().splitlines()
    assert hashes==[r['main_blob'] for r in files.values()]
    return result

PATCH = r"""
    /* Charge one candidate at -9e after the existing exact SRB proof,
     * preserving the existing per-file outer comparison and explicit cap. */
    if (!ultra && qn.mode==KOLMO_MAX && !qn.level) {
        kolmo_params q8=qn;
        q8.level=1;
        uint64_t need=srb_buf_need(tn)+srb_enc_need(&q8,tn)+32768u;
        int eligible=tn>=8192 && need<=mem;
        d_counts counts={0,0,0};
        int change=eligible && d_choose8(t,tn,&counts);
#ifdef D_ALL
        change=eligible;
#endif
        if (change) qn=q8;
#ifdef D_TRACE
        fprintf(stderr,"switch %zu %llu %llu %u %u %u %d\n",tn,
                (unsigned long long)need,(unsigned long long)mem,
                counts.ascii,counts.short_hits,counts.long_hits,change);
#endif
    }
"""
def build(s,d,arm):
    assert arm in ('Gate','Clean','All') and d.is_dir()
    stock=json.loads((PREV/'checks/a/build.json').read_text())
    binaries={}
    for k,pin in PINS.items():
        b=s/k
        assert (b/'.commit').read_text().strip()==pin
        for file in ('driver.c','clean','build/libkolmo.a'):
            assert sha(b/file)==stock[k]['stock']['files'][file]
        binaries[k]=sha(b/'clean')
    out=d/arm
    out.mkdir()
    # Use the tracked export only, never a research-tree source as the baseline.
    subprocess.run(['tar','-xf','-'],input=git('archive',PINS['M'],'src'),cwd=out,check=True)
    f=out/'src/core/compress.c'
    code=f.read_text()
    def inject(point,extra):
        nonlocal code
        assert code.count(point)==1,point
        code=code.replace(point,extra+'\n'+point)
    inject('static int64_t srb_compress_frame(', (HERE/'gate.h').read_text())
    inject('    srb_release();\n    srb_active = 1;',PATCH)
    point='if (!so.max_layout || srb_forward(s, n, &so, &t, &tn, &st))'
    assert code.count(point)==1
    code=code.replace(point,r'''int dr=so.max_layout?srb_forward(s,n,&so,&t,&tn,&st):-3;
#ifdef D_TRACE
    fprintf(stderr,"attempt %d %zu\n",dr,tn);
#endif
    if (dr)''')
    inject('    if (in9 && (z <= 0',r'''#ifdef D_TRACE
    fprintf(stderr,"price %lld %lld %lld %llu\n",(long long)z,
            (long long)z9,(long long)b,(unsigned long long)rl);
#endif''')
    f.write_text(code)
    flags=['-DD_TRACE'] if arm!='Clean' else []
    if arm=='All':flags+=['-DD_ALL']
    lib=s/'M'/'build/libkolmo.a'
    cmd=['cc',*FLAGS,*flags,'-Isrc','src/kolmo.c',str(s/'M'/'driver.c'),
         str(lib),'-o','lab','-Wl,-dead_strip' if sys.platform=='darwin' else '-Wl,--gc-sections',
         '-lpthread','-lm']
    subprocess.run(cmd,cwd=out,env=ENV,check=True)
    receipt=dict(cmd=cmd,arm=arm,stock=binaries,pin=PINS['M'],lab=sha(out/'lab'),library=sha(lib),
                 cc=subprocess.check_output(['cc','--version'],text=True).splitlines()[0],
                 gate=sha(HERE/'gate.h'),wrapper=sha(f),platform=platform.machine())
    (d/(arm+'.json')).write_text(json.dumps(receipt,indent=2)+'\n')

if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    if sys.argv[1]=='inventory':
        Path(sys.argv[2]).write_text(json.dumps(inventory(),indent=2,sort_keys=True)+'\n')
    else:
        build(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve(),sys.argv[3])
