"""Untimed replay. Selector sees only input bytes. Prices computed after emission."""
from inputs import generate, here, inputs, out
import csv, hashlib, subprocess, sys
sys.path.insert(0,str(here.parent/'phase4f'))
import replay, stress

def cases():
    for i,r in enumerate(generate()):
        yield r['panel'],r['name'],(inputs/f'{i}.bin').read_bytes(),r
    transfer=list(csv.DictReader((here.parent/'phase4f/evidence/transfer.csv').open()))
    for i,(_,name,b) in enumerate(replay.corpus(None,'transfer')):
        r=transfer[i]
        assert name==r['case'] and replay.sha(b)==r['sha256']
        yield 'transfer',name,b,r
    for name,b in stress.cases():
        yield 'stress',name,b,{}

configs=dict(A=('ref',4),B=('ref',6),C=('scalar',4),D=('simd',4),
             E=('ref','off'),F=('ref','on'),G=('full','on'),H=('full','safe'))
names='small large auto copy predict mean'.split()
def run(i,panel,name,b,r):
    raw=inputs/f'{i}.bin'
    raw.write_bytes(b)
    row=dict(panel=panel,name=name,n=len(b),sha256=replay.sha(b),c18=r.get('c18',''),c18_rc=r.get('c18_rc',''))
    frames={}
    detail=[]
    prices={-1:len(b)+20}
    def emit(label,exe,policy):
        path=out/f'{label}.p4x'
        info=subprocess.check_output([out/exe,str(policy),'1',raw,path],text=True).split()
        fnv=info.pop(0)
        a,actual,z,h,d,reason,sample,probes=map(int,info)
        if 'fnv' in r: assert fnv==r['fnv'],(name,fnv,r['fnv'])
        frame=path.read_bytes()
        assert len(frame)==z
        if a in prices: assert prices[a]==z
        prices[a]=z
        detail.append(dict(panel=panel,name=name,config=label,planned=a,stored=actual,
                           frame=z,encode_heap=h,decode_heap=d,sha256=replay.sha(frame),
                           reason=reason if isinstance(policy,str) else '',
                           sample=sample if isinstance(policy,str) else '',
                           probes=probes if isinstance(policy,str) else '',verified=1))
        return frame
    for label,(exe,policy) in configs.items():
        frames[label]=emit(label,exe,policy)
        row[label]=len(frames[label])
    assert frames['A']==frames['C']==frames['D']
    assert frames['F']==frames['G']
    for k in 'AF':
        subprocess.run([out/'full','read','1',raw,out/f'{k}.p4x'],check=True,stdout=subprocess.DEVNULL)
    for j,key in enumerate(names):
        if key+'_frame' in r: size=int(r[key+'_frame'])
        elif 'b'+str(j) in r: size=int(r['b'+str(j)])
        else:
            emit('oracle'+str(j),'ref',j)
            continue
        cost=20+min(len(b),size)
        if j in prices: assert prices[j]==cost,(name,j,cost,prices[j])
        prices[j]=cost
    assert set(prices)==set(range(-1,7))
    for j in range(-1,7): row['arm'+str(j)]=prices[j]
    row['oracle']=min(prices.values())
    row['best']='|'.join(str(a) for a in sorted(prices) if prices[a]==row['oracle'])
    for k in 'EFGH':
        row['regret_'+k]=row[k]-row['oracle']
    row['verified']=1
    return row,detail

def write(path,rows):
    with path.open('w') as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0]),lineterminator='\n')
        w.writeheader()
        w.writerows(rows)

if __name__=='__main__':
    if not __debug__: raise RuntimeError('requires assertions')
    replay.background()
    rows,details=[],[]
    for i,case in enumerate(cases()):
        row,detail=run(i,*case)
        rows.append(row)
        details.extend(detail)
        print(i,row['name'],row['A'],row['G'],row['H'],row['oracle'],flush=True)
        write(out/'panel.csv',rows)
        write(out/'frames.csv',details)
    assert len(rows)==41
