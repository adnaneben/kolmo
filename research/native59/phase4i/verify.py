"""Offline receipts only. No transfer generation, timing, remote or compilation."""
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import csv,hashlib,json,os,sys,subprocess,tempfile
from collections import Counter
import score
P=Path(__file__).resolve().parent
D=P/'evidence'
root=P.parents[2]
if not __debug__:raise RuntimeError('assertions required')
def digest(f):return hashlib.sha256(f.read_bytes()).hexdigest()
def table(path):
    with path.open() as f:return list(csv.DictReader(f))
def task(name,*args):
    subprocess.run([sys.executable,'-B',str(P/name),*args],check=True,cwd=root,stdout=subprocess.DEVNULL)
    print(name,'verified',flush=True)
def amendments():
    """AMENDMENTS.json (2026-12-16 review fixes) binds each harness file changed or added
    after the evidence to its recorded digest. SHA256SUMS and LOCK.json stay the record of
    the files that produced the evidence; any change not listed there still fails."""
    path=P/'AMENDMENTS.json'
    return json.loads(path.read_text())['files'] if path.exists() else {}
def check():
    manifest=P/'SHA256SUMS'
    files={str(f.relative_to(P)):digest(f) for f in P.rglob('*')
           if f.is_file() and f not in (manifest,P/'AMENDMENTS.json') and '__pycache__' not in f.parts}
    assert all(not f.is_symlink() for f in P.rglob('*'))
    amend=amendments()
    recorded=dict(files)
    for rel,a in amend.items():
        assert files.get(rel)==a['amended'],('amended file differs from AMENDMENTS.json',rel)
        if a['locked'] is None:del recorded[rel]
        else:recorded[rel]=a['locked']
    assert manifest.read_text()==''.join(f'{v}  {k}\n' for k,v in sorted(recorded.items()))
    lock=json.loads((P/'LOCK.json').read_text())
    assert digest(P/'LOCK.json')=='61f31800fd2b26356ca400d04e5b5955f24d47dba1fd55cea897e2ed4ca95c00'
    assert lock['panel']==score.catalog('transfer')
    for rel,h in lock['sources'].items():
        now=digest(P/rel)
        assert now==h or (rel in amend and amend[rel]['locked']==h and amend[rel]['amended']==now),rel
    if amend:print(len(amend),'files amended after the evidence, each bound in AMENDMENTS.json',flush=True)
    builds=json.loads((D/'builds.json').read_text())
    for name,h in lock['binaries'].items():
        key,_,suffix=name.partition('-')
        obj=builds['direct'][name] if name in builds['direct'] else builds[key][suffix]
        assert obj['sha']==h
    assert {p:builds[p]['pin'] for p in lock['pins']}==lock['pins']
    assert Counter(r['baseline'] for r in table(P/'c/inventory/codecs.csv'))=={'M':27,'R':21,'R0':21}
    assert not json.loads((P/'b/qualification/matrix.json').read_text())['authorized']
    details=json.loads((P/'coverage.json').read_text())
    for key,n,*notes in details['separate']:
        with (P/key).open() as fp:
            assert sum(1 for _ in fp)==n+int(key.endswith('.csv')),key
    print(len(files),'phase files and source lock verified')
    for name in ['d/test_dashboard','a/verify_panel','a/verify_io','b/verify','special/check','checks/verify']:
        task(name+'.py')
    live=table(P/'f/evidence/schedules.csv')
    for r in live:
        assert int(r['held'])<=int(r['cap']) and int(r['granted'])<=int(r['team'])
    assert {int(r['team']) for r in live}=={1,2,4,10}
    faults=table(P/'f/evidence/faults.csv')
    assert Counter(r['outcome'] for r in faults)==dict(preserved=6,already_declined=7,pack_failed=42,read_failed=14)
    assert int(faults[21]['fault_peak'])==1343648
    assert len(list(score.rows(P/'d/word.jsonl')))==12
    for g in score.rows(D/'graphs.jsonl'):
        m,o=g['plan'],g['obs']
        score.dash.check_observation(m,o)
        assert o['trace_equal'] and o['blocks'][0]['codec']=='12' and g['delta'] in [718,719]
    arms=list(score.rows(D/'contrasts.jsonl'))
    caps=[r['bounds'] for r in arms if 'bounds' in r]
    assert len(caps)==88
    for r in caps:
        assert r['declared_read']>0 and r['short_memory']==-12
        assert all(r[k]<0 for k in ('cut','extra','checksum','short_out'))
    for trial in ['dev','transfer']:
        for x in (r for r in table(D/'summary.csv') if r['arm']=='PM' and r['control']=='M'
            and r['split']==trial and r['level']=='9' and r['t']=='1'):
            assert int(x['delta'])=={'dev':-448,'transfer':-258}[trial]
    with tempfile.TemporaryDirectory() as work:
        score.run(Path(work))
        import stack_score
        stack_score.audit(Path(work))
        for f in Path(work).iterdir():
            # Browser gzip bytes can differ by zlib version. Compare uncompressed data.
            if f.suffix=='.html':
                import base64,gzip
                def page(path):
                    head,rest=path.read_text().split('id="data">',1)
                    body,tail=rest.split('</script>',1)
                    return head,gzip.decompress(base64.b64decode(body)),tail
                assert page(f)==page(D/f.name)
            else:assert f.read_bytes()==(D/f.name).read_bytes(),f.name
    sys.path.insert(0,str(P/'c'))
    import panel
    for (case,raw),r in zip(panel.cases(),score.rows(P/'c/panel.jsonl'),strict=True):
        assert case==r['case'] and hashlib.sha256(raw).hexdigest()==r['sha256']
        for name,modal in [('full',True),('no_modal',False)]:
            z,w,cols=panel.oracle(raw,modal)
            rec=r[name]
            assert rec['used']==min(z,len(raw))
            if z<len(raw):assert rec['columns']==[list(v) for v in cols] and w==rec['width']
            else:assert rec['status']=='decline' and rec['best_candidate']==z
    print('Phase 4I receipts verified. Independent results remain unscored.')
if __name__=='__main__':check()
