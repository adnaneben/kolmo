"""Collect original traces once, from private scratch binaries."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/e/collect.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import csv,io,json,sys
from pathlib import Path
from build import digest, HOME

def collect(work,out):
    builds=json.loads((work/'build.json').read_text())
    outputs={"serial":[],"group":[],"deny":[]}
    failed={}
    for case,meta in builds['build'].items():
        p=work/case
        assert digest((p/'run').read_bytes())==meta['files']['run']
        lines=(p/'raw.csv').read_text()
        error=(p/'err.log').read_text().strip()
        if error:failed[case]=error
        if (p/'fault.csv').exists():
            assert case=='M-slab-O'
            assert not (p/'fault.log').read_text()
            assert (p/'corrected.c').read_bytes()==(HOME/'run.c').read_bytes()
            cmd=meta['commands'][1]
            builds['resumed']={'run':digest((p/'corrected').read_bytes()),
                'driver':digest((p/'corrected.c').read_bytes()),
                'command':['corrected' if x=='run' else 'corrected.c' if x=='run.c' else x for x in cmd],
                'args':['faults','../M-stock-O/03.bin']}
            lines+=(p/'fault.csv').read_text()
        for row in csv.reader(io.StringIO(lines)):
            kind,*fields=row
            if kind=='serial':
                wire=(p/('%02d.bin'%int(fields[0]))).read_bytes()
                assert len(wire)==int(fields[3])
                assert wire==(work/(case.split('-')[0]+'-stock-O')/('%02d.bin'%int(fields[0]))).read_bytes()
                fields.append(digest(wire) if wire else '-')
            outputs[kind].append([case,*fields])
    builds['errors']=failed
    out.mkdir(exist_ok=True)
    (out/'builds.json').write_text(json.dumps(builds,indent=2,sort_keys=True)+'\n')
    header={'serial':'case,id,n,sub,z,enc_calls,enc_bytes,enc_high,enc_idle,selected,dec_calls,dec_bytes,dec_high,dec_idle,dec_selected,wire',
            'group':'case,team,readers,cap,refused,barrier_live,sum_high,calls,requested,after_join',
            'deny':'case,reader,ordinal,count,site,success,high,retry'}
    for k,rows in outputs.items():
        with (out/(k+'.csv')).open('w') as f:
            w=csv.writer(f,lineterminator='\n'); w.writerow(header[k].split(',')); w.writerows(rows)

if __name__=='__main__':collect(Path(sys.argv[1]),Path(sys.argv[2]))
