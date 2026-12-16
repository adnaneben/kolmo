"""Offline verification of the 4I.4B/C decision. No compressor, transfer or network."""
# SPDX-License-Identifier: Apache-2.0
import hashlib, json, os, re, subprocess, sys, tempfile
from pathlib import Path
from collections import Counter
import score

D=Path(__file__).resolve().parent
H=D.parent/'phase4i'
E=D/'evidence'
def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
def read(p):
    return json.loads(p.read_text())
def amendments(folder):
    """AMENDMENTS.json (2026-12-16 review fixes) binds each harness file changed or added
    after the evidence to its recorded digest. SHA256SUMS stays the record of the files
    that produced the evidence; any change not listed there still fails."""
    path=folder/'AMENDMENTS.json'
    return read(path)['files'] if path.exists() else {}
def manifest():
    all_files={}
    for p in D.rglob('*'):
        assert not p.is_symlink(),p
        if p.is_file() and '__pycache__' not in p.parts and p not in (D/'SHA256SUMS',D/'AMENDMENTS.json'):
            all_files[p.relative_to(D).as_posix()]=digest(p)
    amend=amendments(D)
    for rel,a in amend.items():
        assert all_files.get(rel)==a['amended'],('amended file differs from AMENDMENTS.json',rel)
        if a['locked'] is None:del all_files[rel]
        else:all_files[rel]=a['locked']
    expected=''.join(all_files[k]+'  '+k+'\n' for k in sorted(all_files))
    assert expected==(D/'SHA256SUMS').read_text(), 'directory or digest mismatch'
    assert digest(H/'SHA256SUMS')=='01fa8147d7316ef5d983c0a4f38147c1a7adec9a6259ee3d21914d1e95251966'
    prior=amendments(H)
    for row in (H/'SHA256SUMS').read_text().splitlines():
        sha,name=row.split('  ',1)
        now=digest(H/name)
        assert now==sha or (name in prior and prior[name]['locked']==sha and prior[name]['amended']==now),name
    links=0
    for doc in D.rglob('*.md'):
        for ref in re.findall(r'\]\(([^)\n]+)\)',doc.read_text()):
            if ref.startswith(('https://','http://','#')):continue
            assert (doc.parent/ref.split('#')[0]).exists(), (doc,ref)
            links+=1
    print('Validated',len(all_files),'research digests, prior manifest and',links,'local document links',flush=True)

def identities():
    b,old=read(E/'builds.json'),read(H/'evidence/builds.json')
    m=read(D/'matrix.json')
    assert b['archive']==read(H/'checks/paths-build.json')['M']['lib']
    assert b['M']==m['pins']['M']
    assert len(b['binaries'])==9
    for a in ('M','R','R0','N'):
        for v in (['clean','trace','scalar'] if a=='N' else ['clean','trace']):
            assert b['binaries'][a+'-'+v]==(b if a=='N' else old[a])[v]['sha']
    assert m['splits']==dict(Counter(x['split'] for x in read(D/'recipes.json')))
    assert not any(p.exists() for p in (D/'LOCK.json',E/'fresh.jsonl',D/'f/fresh.json'))
    assert m['budget']['independent']==m['budget']['timing']==0
    assert read(D/'qualification.json')['authorized_invocations']==0

def results(temp):
    a=score.rows('dev.jsonl')
    b=score.rows('aux.jsonl')
    assert len(a)==4680 and len(b)==456
    assert sum(r['route']=='periodic' for r in a+b)==108
    assert all(r['status']=='ok' and r['memory']==1<<30 and r['cap']==2*r['n']+4096 and
               0<r['declared']<=r['memory'] and r['size']<=r['cap'] and
               r['source']==r['restored'] and r['trace_equal'] for r in a+b)
    assert {r['workers'] for r in a}=={1}
    assert {(r['workers'],r['t']) for r in b if r['key']=='s3'}=={(i,i) for i in (1,2,4,10)}
    c=score.checks(a,b)
    aux=[x for x in c if x['panel']=='aux']
    assert len(c)==3738 and len(aux)==228
    assert sum(r['delta']>0 for r in aux)==12
    assert sum(r['added'] for r in aux)==2 and sum(r['worse'] for r in aux)==4
    assert sum((r['stock_over_probe'] or 1)<=.125 for r in aux)==33
    assert max((r['delta'],r['key']) for r in aux)==(1178,'spike8x128')
    p=[r for r in c if r['panel']=='dev' and r['team']==1]
    assert all(r['delta']<=0 and not r['worse'] for r in p)
    assert all(r['delta']==0 for r in p if r['level']<8)
    for ctl in ('M','R','R0'):
        for l,stock,new in ((8,84596,84506),(9,80081,80021),(10,70165,70124)):
            rows=[r for r in p if r['control']==ctl and r['level']==l]
            assert len(rows)==39 and sum(r['base'] for r in rows)==stock
            assert sum(r['new'] for r in rows)==new and new*100>98*stock
            assert [r['key'] for r in rows if r['delta']] == ['cadence']
    lines=(E/'safety.txt').read_text().splitlines()
    lengths=[int(x.split('result=')[1].split()[0]) for x in lines[:-1]]
    assert len(lengths)==24 and sum(z>0 for z in lengths)==15 and sum(lengths)==834
    assert lines[-1]=='successful=15 cuts=834 flips=6672 same_output_aliases=0'
    score.report(temp)
    for name in ('effects.csv','adverse.csv','historical-8.csv','sensitivity.json','index.html'):
        assert digest(temp/name)==digest(E/name),name

def main():
    if not __debug__:raise SystemExit('Python assertions required')
    manifest()
    identities()
    with tempfile.TemporaryDirectory() as t:
        env=dict(os.environ,T=t,PYTHONDONTWRITEBYTECODE='1')
        for job in ('a/verify.py','b/verify.py','c/verify.py','d/verify.py','e/verify.py',
                    'f/verify.py','f/image_check.py','f/primary.py --split dev','boundaries.py audit'):
            script,*args=job.split()
            subprocess.run([sys.executable,'-B',str(D/script),*args],check=True,env=env)
        results(Path(t))
        subprocess.run(['node',str(D/'test_dashboard.js')],check=True,env=env)
    print('PASS · 4I.4C rejection reproduced · 0 locks · 0 fresh evaluations · 0 qualification invocations')
if __name__=='__main__':main()
