"""No workloads. Verify the tracked package, original inputs and accounting offline."""
# SPDX-License-Identifier: Apache-2.0
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys

from history import history
from panel import fit,transfer,generate
from report import load,report
root=Path(__file__).resolve().parent
evidence=root/'evidence'


def hashes():
    files=subprocess.check_output(['git','ls-files','-z','--','.'],cwd=root).decode().strip('\0').split('\0')
    assert 'verify.py' in files
    return ''.join(sha256((root/name).read_bytes()).hexdigest()+'  '+name+'\n'
                   for name in sorted(files) if name!='SHA256SUMS')


def check(d):
    assert history()==json.loads((root/'history.json').read_text())
    manifest={}
    for k in fit+transfer:
        seed,raw=generate(k)
        manifest[k]=(seed,len(raw),sha256(raw).hexdigest())
    rows=[]
    for label in ['controls','product']:
        for split in ['fit','transfer','coverage']:
            for r in load(d,label+'-'+split):
                assert r['stage']==split
                assert split=='coverage' or r['key'] in (fit if split=='fit' else transfer)
                assert r['cap']==2*r['n']+4096
                if r['size'] is not None:
                    assert r['size']==sum(r['costs'].values())
                    assert all(v>=0 for v in r['costs'].values())
                    if 'total_bits' in r:
                        assert r['total_bits']==8*r['size']
                if label=='product':
                    assert r['memory']==1<<30 and r['clean_trace_equal']
                    assert r['trace']['rc']==r['size'] and 0<r['trace']['declared']<=1<<30
                    old=r['arm'] in ('Q','Q2')
                    assert len(r['stock_reads'])==3
                    if old:
                        assert set(r['stock_reads'].values())=={r['source']}
                    else:
                        assert r['portable_equal'] and all(v<0 for v in r['stock_reads'].values())
                        for b in r['blocks']:
                            assert b['codec'] not in (5,18)
                            assert all(l['codec'] not in (5,18,50) for l in b.get('leaves',[]))
                            if b['codec']==50:
                                assert len(b['intermediate_sha'])==64 and b['tag'] in 'bej'
                elif r['size'] and r['arm'] not in ('H','A','noMix'):
                    assert len(r['readers'])==3 and set(r['readers'].values())=={r['source']}
                    if r['arm'] in ('M','R','R0'):
                        assert r['trace_equal'] and r['memory_limit']==1<<30
                rows.append(r)
    for r in load(d,'primitive'):
        assert r['portable_equal'] and r['reference']==bool(r['size'])
        assert sum(r['bits'].values())==8*(r['size'] or 0)
        rows.append(r)
    assert len(rows)==1770
    for r in rows:
        assert (r['seed'],r['n'],r['source'])==manifest[r['key']]
        if r['size'] is None:
            assert r['wire'] is None and r['restored'] is None
        else:
            assert 0<r['size']<=r['cap'] and r['source']==r['restored'] and len(r['wire'])==64
    nested=load(d,'nested')
    assert sorted(r['occurrences'] for r in nested)==[3,6]
    for r in nested:
        assert sum(v['wire']==r['outer'] for v in rows)==r['occurrences']
        assert r['private_block']['tag']=='b' and r['stock_block']['codec']==18
        assert len(r['private_block']['intermediate_sha'])==64
    assert len(load(d,'limits'))==5
    for row in load(d,'limits'):
        assert row['source']==row['restored']==manifest[row['key']][2]
        assert row['results'][0]>0 and all(j<0 for j in row['results'][1:])
    assert len(load(d,'after'))==6
    for r in load(d,'after'):
        assert r['delta']==r['veto']['size']-r['T']['size']
        assert all(r[k]['restored']==r['source'] for k in ('M','R','T','veto'))
    for name,value in report(d).items():
        assert (evidence/name).read_text()==value, name
    print(len(rows),'recorded comparisons,',sum(r['size'] is not None for r in rows),'successful, all restored')


def compare(d):
    for path in sorted(evidence.glob('*.jsonl')):
        for_compare=[]
        for directory in (d,evidence):
            table=load(directory,path.stem)
            for r in table:
                r.pop('exe',None)
                if 'calls' in r:
                    r['calls'].sort()
                if 'trace' in r:
                    r['trace']['attempts'].sort()
            for_compare.append(table)
        assert for_compare[0]==for_compare[1], path.name


if __name__=='__main__':
    if not __debug__:
        raise RuntimeError('assertions required')
    if sys.argv[1:]==['--seal']:
        (root/'SHA256SUMS').write_text(hashes())
    assert (root/'SHA256SUMS').read_text()==hashes()
    check(evidence)
    for script in [['a/verify.py'],['path/paths.py','verify'],['d/verify.py'],['e/verify.py']]:
        subprocess.run([sys.executable,'-B',str(root/script[0]),*script[1:]],
                       cwd=root.parents[2],check=True)
    if len(sys.argv)>1 and sys.argv[1]!='--seal':
        target=Path(sys.argv[1])
        check(target)
        compare(target)
    print('Phase 4H package verified. No timing or qualification inference.')
