"""Offline evidence invariants. With an argument, additionally compare a new guarded replay."""
import csv
import json
from pathlib import Path
import sys

from build import HERE, PINS
from control import digest, check
from probes import trials, words


def read(path, group):
    return [json.loads(row) for row in (path/(group+'.jsonl')).read_text().splitlines()]


def audit(root, replay=False):
    lineage = json.loads((root/'lineage.json').read_text())
    paths = (root/'paths.tsv').read_bytes()
    check(digest(paths)==lineage['paths_tsv_sha256'],'source matrix')
    indexed = {r['path']:r for r in csv.DictReader(paths.decode().splitlines(), delimiter='\t')}
    for key, pin in PINS.items():
        data = lineage['systems'][key]
        check(pin==data['pin'],key)
        check(data['files']['driver.c']==digest((HERE/'driver.c').read_bytes()), 'driver drift')
        if replay:
            for path,expected in data['files'].items():
                check(digest((root/key/path).read_bytes())==expected,path)
        check(data['probe']['bwt']==[17,96,2,0,4<<20,0],'defaults')
        check(data['probe']['rebuild']==(512 if key=='M' else 0),'rebuild switch')
        check([z[0] for z in data['probe']['levels']]==list(range(1,11)), 'levels')
    for path in lineage['verified_review']:
        check(len({indexed[path][a+'_sha256'] for a in PINS})==1, path)
    check(indexed['src/codecs/bwt_stream.c']['M_git_blob']=='352915fd88c01387840ca04006003a02390fd181','stream')
    d = lineage['comparisons']['R_to_M']
    check(len(d['src'])==57 and d['primitive']==['src/algo/bigmem.h'],'lineage')
    check((d['ledger']['shared'],d['ledger']['identical'],d['ledger']['added'])==(580,567,150),'ledger')
    traces, restored, rejected = 0,0,0
    for group in ('bounds','rebuild','limits'):
        rows = read(root,group)
        if group != 'limits':
            plan = list(trials(group))
        else:
            data = (b'Fresh boundaries. '+words(3400))[:16387]
            plan = [('limits',data,key,9,1,False) for key in PINS]
        check(len(plan)==len(rows),group)
        frames = {}
        for row, (key,x,arm,level,t,rb) in zip(rows,plan):
            if group != 'limits':
                check((row['case'],row['level'],row['threads'],row['rebuild'])==(key,level,t,rb),'plan')
            else:
                check(row['half_gib']==row['floor_less_one']==row['need_less_one']==-12,'memory')
                check(row['floor']==1<<30 and row['declared']==row['need'],'declared')
                check(row['source']==digest((HERE/'limits.c').read_bytes()),'limits source drift')
                if replay:
                    check(row['binary']==digest((root/arm/'limits').read_bytes()),'limit driver')
            check((arm,len(x),digest(x),2*len(x)+4096)==(row['arm'],row['n'],row['input_sha256'],row['cap']),'input')
            check(row['bytes']==row['rc']==sum(row['costs'].values()) and row['total_bits']==row['bytes']*8,'costs')
            frame = row['frame_sha256']
            check(frames.setdefault((key,arm,rb),frame)==frame and len(frame)==64, 'determinism')
            if arm in PINS:
                check(row['trace_equal'] and row['memory_limit']==1<<30,'trace')
                traces += 1
            if rb:
                b = row['blocks'][0]
                check((b['codec'],b['nested']['blocks'][0]['codec'])==((58,18) if key=='member' else (20,7)),'nested')
            if key=='word16':
                z = row['boundary']
                check(z['truncated'][0]<0 and z['encode_one_short']['rc']==-3,'short')
                check(z['encode_exact']['frame']==frame,'exact capacity')
                check(z['tail']==([-1,None] if arm in PINS else [0,digest(x)]),'tail')
            for reader in PINS:
                if rb and reader!='M':
                    check(row['readers'][reader]==-1,'refusal')
                    rejected += 1
                else:
                    check(row['readers'][reader]==digest(x),'reader')
                    restored += 1
    check((traces,restored,rejected)==(24,69,12),'coverage')
    print('controls:',traces,'trace matches,',restored,'restores,',rejected,'expected cross-version refusals')


if __name__ == '__main__':
    audit(HERE)
    if len(sys.argv)==2:
        root = Path(sys.argv[1])
        audit(root,True)
        check((root/'paths.tsv').read_bytes()==(HERE/'paths.tsv').read_bytes(), 'source drift')
        for group in ('bounds','rebuild','limits'):
            for old,new in zip(read(HERE,group), read(root,group)):
                for row in [old,new]:
                    row.pop('binary',None)
                    row['calls']=sorted(row.get('calls',[]))
                check(old==new, ('wire or trace drift',group,old.get('case'),old['arm']))
