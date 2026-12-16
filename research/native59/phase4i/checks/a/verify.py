"""Normalize repeated fields losslessly and validate effective service and inventory."""
# SPDX-License-Identifier: Apache-2.0
import csv
import hashlib
import json
from pathlib import Path
import re
import tempfile
import history
import sys
import catalog
import probe

HERE = Path(__file__).resolve().parent


def require(test, msg):
    if not test:
        raise ValueError(msg)


def compact(rows):
    # Normalize repeated content. Every record can be reconstructed unambiguously.
    tables = {}
    keys = {}
    index = []
    for row in rows:
        if tables:
            require(row.keys()==tables.keys(), 'schema')
        idx = []
        for field in sorted(row):
            value = row[field]
            key = json.dumps(value,sort_keys=True)
            dictionary = tables.setdefault(field,[])
            column = keys.setdefault(field,{})
            if key not in column:
                column[key] = len(dictionary)
                dictionary.append(value)
            idx.append(column[key])
        index.append(idx)
    return dict(tables=tables, indexes=index, fields=sorted(tables))


def restore(body):
    columns = body['fields']
    require(len(columns)==len(set(columns)) and columns==sorted(body['tables']), 'columns')
    for idx in body['indexes']:
        require(len(idx)==len(columns) and all(type(v)==int and v>=0 for v in idx), 'index')
        yield {k:body['tables'][k][v] for k,v in zip(columns,idx)}


def collect(source):
    rows = [json.loads(r) for i in range(1,11)
            for r in (source/('alias-%02d.jsonl'%i)).read_text().splitlines()]
    normalized = compact(rows)
    require(rows==list(restore(normalized)), 'lossy normalization')
    check(rows)
    (source/'aliases.json').write_text(json.dumps(normalized,sort_keys=True,separators=(',',':'))+'\n')


def check(rows):
    receipt = json.loads((HERE/'build.json').read_text())
    expect = {(k,lv,label):(args,env,b) for k in probe.PINS for lv in range(1,11)
              for label,args,env,b in probe.forms(k,lv)}
    data = probe.witness()
    raw = hashlib.sha256(data).hexdigest()
    wire = {}
    for row in rows:
        k,lv,label = (row[f] for f in ('system','level','spelling'))
        args,env,b = expect.pop((k,lv,label))
        require(row['argv']==args+['-M','1G','-T1','-c','-'] and row['environment']==env, 'invocation')
        require(row['effective_rebuild']==b and row['rebuild_available']==(k=='M'), 'service')
        level,mode,sublevel,flags,block,floor = receipt[k]['stock']['probe']['levels'][lv-1]
        require(level==lv and row['params']==[mode,sublevel,1,block,flags|512*b,1<<30], 'parameters')
        require(floor<=1<<30 and 0 < row['declared']<=1<<30, 'declaration')
        require(row['n']==len(data) and row['source']==row['restored']==raw, 'source')
        require(row['api_clean_trace'] and re.fullmatch('[0-9a-f]{64}',row['wire']) and row['size']>0,
                'hash')
        for pin in probe.PINS:
            if row['route'].startswith('SRB/') and pin!='M':
                require(isinstance(row['readers'][pin],int) and row['readers'][pin]<0, 'refusal')
            else:
                require(row['readers'][pin]==raw,'reader')
        ident = (row['size'],row['wire'],row['route'],row['readers'],row['declared'])
        require(row['route']=='STORE/t0' and row['size']==len(data)+52,'control result')
        require(ident==wire.setdefault((k,lv,b),ident),'alias disagreement')
    require(not expect and len(wire)==40,'missing aliases')
    for lv in range(1,11):
        a,b = (wire['M',lv,on] for on in [False,True])
        require(b[0]<=a[0] and b[:3]==a[:3], 'effect')
        print(lv, a[0],a[2],b[0],b[2],wire['R',lv,False][0],wire['R0',lv,False][0])
    print('alias rows',len(rows),'effective controls',len(wire),'input',len(data),raw)


def inventory():
    with tempfile.TemporaryDirectory() as td:
        path = Path(td)/'history.csv'
        history.aggregate(path)
        require(path.read_bytes()==(HERE/'history.csv').read_bytes(),'historical drift')
    receipt = json.loads((HERE/'build.json').read_text())
    sources = json.loads((HERE/'sources.json').read_text())
    registry = list(csv.DictReader((HERE/'registry.csv').read_text().splitlines()))
    require(receipt['pins']==probe.PINS, 'build pins')
    for filename,digest in receipt['helper_sha256'].items():
        file = HERE/filename if filename=='controls.py' else catalog.H/filename
        require(hashlib.sha256(file.read_bytes()).hexdigest()==digest,'helper')
    prior = json.loads((catalog.H/'lineage.json').read_text())
    require(receipt['source_sha256']==prior['paths_tsv_sha256'], 'source identity')
    for k,pin in probe.PINS.items():
        a = receipt[k]['stock']
        source = sources[k]
        rows = [x for x in registry if x['pin']==k]
        ids = {int(x['id']) for x in rows}
        require(a['pin']==source['commit']==pin and a['probe']==prior['systems'][k]['probe'], 'pin')
        require(len(rows)==len(ids)==(27 if k=='M' else 21) and 59 not in ids, 'registry')
        require({int(r['id']) for r in rows if r['documented']=='read only'}=={5,29}, 'historical')
        require({int(r['id']) for r in rows if r['wire_role']=='leaf'}=={14,15,21,23,27}, 'leaf')
        require(sum(int(x['top_writer']) for x in rows)==len(ids)-7,'writers')
        require(all(not v['delta'] and v['files']==source['core_count']
                    for v in source['mirrors'].values()), 'mirror')
        require(('KOLMO_T_REBUILD' in source['options'])==(k=='M'),'rebuild')
        require('src/algo/sais/LICENSE' in source['tracked_legacy'],'provenance')


if __name__ == '__main__':
    inventory()
    if len(sys.argv)==2:
        collect(Path(sys.argv[1]))
    else:
        check(list(restore(json.loads((HERE/'aliases.json').read_text()))))
