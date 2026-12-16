"""Audit without native libraries. Use --collect SCRATCH only for initial staging."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/a/verify.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import copy,csv,io,json,re,sys
from pathlib import Path
from panel import BASE, OVER, FORCED, MODE, CASES, conditions, shape
D=Path(__file__).resolve().parent
def cells():
    return [(k,r,l,t) for k in CASES for r,l,t in
            [*((r,0,1) for r in FORCED),*conditions(k)]]
def fmt(r):
    return json.dumps(r,sort_keys=True,separators=(',',':'))+'\n'

def check(rows):
    book={}
    expected=set(cells())
    assert len(expected)==316
    for r in rows:
        k,arm,l,t=idx=tuple(r[n] for n in ('key','role','level','team'))
        assert idx in expected and idx not in book
        book[idx]=r
        meta=shape(k)
        assert r['n']==meta['n'] and 52<r['bytes']<=52+r['n']
        assert r['source']==r['restored']
        for field in ('source','wire'):
            assert re.fullmatch('[0-9a-f]{64}',r[field])
        assert r['short']==-12 and 0<r['declared']<=1<<30
        assert (r['codec']==12)==bool(r['graph'])
        if r['graph']:
            assert re.fullmatch('[0-9a-f]{64}',r['graph'])
            assert r['ops'] and r['leaves']
            assert sum(z for c,z in r['leaves'])<r['bytes']-52
        else:
            assert not r['ops'] and not r['leaves']
        if r['private']:
            assert r['codec']==12 and r['flag']==0 and r['ops']==[6] and arm in MODE
            assert MODE[arm] in (1,2) and r['leaves'][0][0]==MODE[arm]
            assert r['leaves'][1]==[0,meta['head']]
        readers=r['readers']
        for label in (*BASE,'native','scalar'):
            if (arm in BASE)==(label in BASE):
                assert readers[label]==r['n']
            else:
                assert readers[label]<0
        if not l:
            assert not r['offer'] and not r['kimg']
            if arm=='Z14':
                assert all(readers['public-'+p]==r['n'] for p in BASE)
                assert not r['graph'] or r['leaves'][0][0]==14
            elif r['codec']==12:
                assert r['private']
                if arm.startswith('A'):assert readers['reference']==r['n']
            else:
                assert r['codec']==0 and r['bytes']==52+r['n']
        if arm in BASE:
            assert not r['offer'] and not r['kimg'] and not r['private'] and r['workers'] is None
        if l and arm in OVER:
            assert r['workers']==1
            assert len(r['kimg'])<=1 and len(r['offer'])<=1
            if r['kimg']:
                assert l>=9 and r['n']>=131072 and r['kimg'][0]['codec']=='31'
            if r['codec']==31:
                assert r['kimg'] and r['bytes']==52+r['kimg'][0]['size']
    assert book.keys()==expected
    for (k,arm,l,t),r in book.items():
        assert r['source']==book[k,'M',8,1]['source']
        assert r['wire']==book[k,arm,l,1]['wire']
        if arm in ('R','R0'):assert r['wire']==book[k,'M',l,1]['wire']
        if arm in ('S1','S2'):assert r['wire']==book[k,'A'+arm[-1],0,1]['wire']
        if l and arm in OVER:
            forced=book[k,arm,0,1]
            if r['offer']:
                event=r['offer'][0]
                assert event['level']==shape(k)['c']*shape(k)['w']
                assert event['codec']==str(810+MODE[arm]) and event['raw']==r['n']
                assert event['size']==(forced['bytes']-52 if forced['codec']==12 else 0)
            if r['private']:
                assert r['offer'] and r['graph']==forced['graph'] and r['bytes']==forced['bytes']
    return book

def effects(book):
    table=io.StringIO()
    w=csv.writer(table,lineterminator='\n')
    w.writerow(['key','level','role','offered','picked','bytes','M','R','R0','Z14','growth_vs_M','inversion','new_vs_M','new_vs_R'])
    for k in CASES:
        def get(r,l):return book[k,'M' if l==7 and r in OVER else r,l,1]['bytes']
        for l in (8,9,10):
            def inv(r):return get(r,l)>get(r,l-1)
            for arm in OVER:
                r=book[k,arm,l,1]
                selected=int(bool(r['graph']) and bool(r['offer']) and r['graph']==book[k,arm,0,1]['graph'])
                w.writerow([k,l,arm,int(bool(r['offer'])),selected,r['bytes'],*[get(a,l) for a in (*BASE,'Z14')],
                            get(arm,l)-get('M',l),int(inv(arm)),int(inv(arm) and not inv('M')),int(inv(arm) and not inv('R'))])
    return table.getvalue()

def run():
    if not __debug__:
        raise SystemExit('assertions required')
    if len(sys.argv)>1:
        assert sys.argv[1]=='--collect'
        t=Path(sys.argv[2])
        tags=['-'.join(map(str,row)) for row in cells()]
        assert sorted((t/'started').read_text().splitlines())==sorted(tags)
        rows=[json.loads((t/(tag+'.json')).read_bytes()) for tag in tags]
        book=check(rows)
        (D/'rows.jsonl').write_text(''.join(map(fmt,rows)))
        (D/'effects.csv').write_text(effects(book))
        for name in ('native.json','scalar.json','safety.out'):
            (D/name).write_bytes((t/name).read_bytes())
    rows=[json.loads(z) for z in (D/'rows.jsonl').read_text().splitlines()]
    b=check(rows)
    assert effects(b)==(D/'effects.csv').read_text()
    builds=json.loads((D.parents[1]/'phase4i/evidence/builds.json').read_text())
    for label in ('native','scalar'):
        build=json.loads((D/(label+'.json')).read_text())
        assert build['pin']==builds['M']['pin'] and build['archive']==builds['M']['archive']
        assert build['stock']=={p:builds[p]['clean']['sha'] for p in BASE}
    assert [tuple(map(int,re.findall(r'=([0-9]+)',row))) for row in (D/'safety.out').read_text().splitlines()]==[
        (1,1,1116,356,362),(2,1,1116,298,304),(1,3,3348,881,887),(2,3,3348,69,75)]
    def sizes(k,l):return [b[k,r,l,1]['bytes'] for r in ('M',*OVER)]
    for l,wanted in ((8,(590313,614105,594155,614105)),(9,(564957,565111,565111,565111)),
                     (10,(540416,541367,541367,541367))):
        assert tuple(map(sum,zip(*(sizes(k,l) for k in CASES))))==wanted
        assert sum(min(sizes(k,l)) for k in CASES)==wanted[0]-(909 if l==8 else 0)
    assert b['bands-3','M',8,1]['leaves']==[[18,60072],[18,84]]
    assert b['bands-3','A1',8,1]['leaves']==[[1,59896],[0,617]]
    assert b['speckle-3','A1',8,1]['private'] and sizes('speckle-3',8)==[68843,78546,67934,78546]
    assert b['speckle-3','A1',9,1]['codec']==31 and b['speckle-3','A1',10,1]['codec']==17
    assert b['ripple-3','A1',8,1]['bytes']==9647 and b['ripple-3','M',8,1]['bytes']==7581
    assert b['noise-1','A1',8,1]['codec']==0 and not b['noise-1','A1',8,1]['offer']
    for a in OVER:
        assert {(r['key'],int(r['level'])) for r in csv.DictReader(io.StringIO(effects(b)))
                if r['role']==a and int(r['new_vs_M'])}=={
            ('ripple-3',8),('contour-1',8),('contour-3',8),('contour-3',10)}
    for what in ('duplicate','missing','parity','false win','wrong hash'):
        r=copy.deepcopy(rows)
        if what=='duplicate':r[-1]=r[0]
        if what=='missing':r.pop()
        if what=='parity':next(i for i in r if i['team']==10)['wire']='0'*64
        if what=='false win':next(i for i in r if i['role']=='M')['private']=True
        if what=='wrong hash':r[0]['restored']='0'*64
        try:check(r)
        except AssertionError:pass
        else:raise RuntimeError(what)
    print('A receipts',len(b),'five ledger mutations refused')
    for l in (0,8,9,10):
        roles=OVER if l==0 else (*BASE,*OVER)
        for a in roles:
            rows=[b[k,a,l,1] for k in CASES]
            vals=[r['bytes'] for r in rows]
            base=[b[k,'Z14' if not l else 'M',l,1]['bytes'] for k in CASES]
            diffs=[v-z for v,z in zip(vals,base)]
            print(l,a,sum(vals),sum(bool(r['offer']) for r in rows),sum(bool(r['private']) for r in rows),
                  sum(v<0 for v in diffs),sum(v==0 for v in diffs),sum(v>0 for v in diffs),min(diffs),max(diffs))

if __name__=='__main__':run()
