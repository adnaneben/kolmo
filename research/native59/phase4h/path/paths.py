"""Check generated buffer anchors against stock regular file and true pipe paths.
The only large case is an isolated level 1 regular-file screen.
"""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import subprocess as sp
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'a'))
from build import PINS, CC, FLAGS, ENV, command
from control import layout, check, digest

GIB = 1<<30
MIB = 1<<20
GROUPS = dict(small=['empty','one','ties','text'],typed=['events','x86','offset'],
              split=['crossing'],large=['s3zeros'])
PANEL = '6dc82271bb32519d0a747d06cd5956b76f91d188'


def generator(root):
    path = HERE.parent/'panel.py'
    if not path.exists():
        path = root/'panel.py'
    src = path.read_bytes()
    check(hashlib.sha1(b'blob %d\0'%len(src)+src).hexdigest()==PANEL, 'generator drift')
    spec = importlib.util.spec_from_file_location('panel',path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    check(set(sum(list(GROUPS.values())[:3],[]))<=set(module.fit),'development only')
    return module.generate


def prepare(root,libs,compile_drivers):
    """Compile or inventory existing adapters against the pinned clean libraries."""
    root.mkdir(exist_ok=True)
    records = dict(driver=digest((HERE/'fd.c').read_bytes()),panel_blob=PANEL,
                   compiler=command(CC,'--version').decode().splitlines(),builds={})
    for arm,pin in PINS.items():
        base = libs / arm
        check((base/'.commit').read_text().strip()==pin, 'library pin')
        args = [CC,*FLAGS,'-Wall','-Wextra','-Werror','-I'+str(base/'src'),
                'research/native59/phase4h/path/fd.c',str(base/'build/libkolmo.a'),
                '-lpthread','-lm','-o',str(root/arm)]
        if compile_drivers:
            command(*args)
        records['builds'][arm] = dict(pin=pin,exe=digest((root/arm).read_bytes()),
            library=digest((base/'build/libkolmo.a').read_bytes()),
            argv=[v.replace(str(libs),'$LIBS').replace(str(root),'$OUT') for v in args])
    (root/'binaries.json').write_text(json.dumps(records,sort_keys=True,indent=2)+'\n')


def call(root,arm,mode,level,encode,data,memory=GIB,limit=0):
    argv = [str(root/arm), 'encode' if encode else 'decode',mode,
            str(level),str(memory),str(limit)]
    if mode=='file':
        with tempfile.TemporaryFile(dir=root) as src, tempfile.TemporaryFile(dir=root) as dst:
            check(src.write(data)==len(data),'short fixture write')
            src.seek(0)
            result = sp.run(argv,stdin=src,stdout=dst,stderr=sp.PIPE,check=True,env=ENV)
            dst.seek(0)
            output = dst.read()
    else:
        result = sp.run(argv,input=data,capture_output=True,check=True,env=ENV)
        output = result.stdout
    rc = int(result.stderr.decode().strip())
    check(rc<0 or rc==len(output), (mode,rc,len(output)))
    return rc,output


def inspect_stream(y,n):
    check(y[:12]==b'CZNS\x01\0\0\0'+struct.pack('<I',MIB),'segment header')
    frames, i = [], 12
    while True:
        z, = struct.unpack_from('<Q',y,i)
        i += 8
        if not z:
            break
        check(z<=len(y)-i,'truncated segment')
        frame = y[i:i+z]
        i += z
        length = min(n-len(frames)*MIB,MIB)
        info = layout(frame,length)
        frames.append(dict(n=length,stored=z,wire=digest(frame),route=info['route']))
    check(i==len(y) and sum(r['n'] for r in frames)==n and len(frames)==(n+MIB-1)//MIB,'end')
    return frames


def anchors(directory,key,arm,data,seed):
    stem = f'{key}.{arm}.9.1.0'
    r = json.loads((directory/(stem+'.json')).read_text())
    y = (directory/(stem+'.bin')).read_bytes()
    check((r['stage'],r['key'],r['arm'],r['rebuild'],r['level'],r['t'],r['seed'],r['memory_limit'])
          == ('fit',key,arm,False,9,1,seed,GIB),'buffer parameters')
    check(r['cap']==2*len(data)+4096 and r['source']==r['restored']==digest(data) and
          r['size']==len(y) and r['wire']==digest(y) and r['trace_equal'] and
          all(r['readers'][a]==digest(data) for a in PINS),'buffer evidence')
    return dict(stored=len(y),wire=r['wire'],memory=r['declared'],route=r['route'],cap=r['cap']),y


def row(root,base,generate,key,arm):
    seed,data = generate(key)
    large = key=='s3zeros'
    n,level = len(data),1 if large else 9
    result = dict(key=key,arm=arm,t=1,n=n,source=digest(data),seed=seed,level=level,mem=GIB)
    if not large:
        result['buffer'],reference = anchors(base,key,arm,data,seed)
    for mode in (['file'] if large else ['file','pipe']):
        rc,y = call(root,arm,mode,level,True,data)
        check(rc>0 and rc<=2*n+4096, (arm,key,mode,rc,'encode'))
        obj = dict(stored=len(y),wire=digest(y),readers={})
        result[mode] = obj
        if mode=='pipe':
            frames = inspect_stream(y,n)
            obj.update(frames=frames,overhead=20+8*len(frames))
            if len(frames)==1:
                obj['inner_equal'] = y[20:-8]==reference
            obj['max_output'] = n
        else:
            item = layout(y,n)
            obj.update(route=item['route'],blocks=len(item['blocks']),nominal=item['nominal'])
            if not large:
                obj['buffer_equal'] = y==reference
        for reader in PINS:
            rc,raw = call(root,reader,mode,level,False,y,limit=n if mode=='pipe' else 0)
            check(rc==n and raw==data and digest(raw)==result['source'],(reader,arm,key,mode,rc))
            obj['readers'][reader] = digest(raw)
            del raw
        if key=='events':
            # This is a single-frame stream. Its memory declaration must be the buffer's.
            check(obj['inner_equal'] if mode=='pipe' else obj['buffer_equal'],'different declaration')
            need = result['buffer']['memory']
            trials = {}
            for kind,m,limit in [('exact',need,n),('short',need-1,n)]:
                code,raw = call(root,arm,mode,level,False,y,m,limit if mode=='pipe' else 0)
                trials[kind] = dict(rc=code,emitted=len(raw),sha256=digest(raw))
                if code>=0:
                    check(raw==data,'wrong constrained decode')
            obj['memory_tests'] = trials
        if mode=='pipe' and key in ('events','crossing'):
            code,raw = call(root,arm,mode,level,False,y,limit=n-1)
            check(code<0 and raw==data[:len(raw)],'expected output refusal')
            obj['output_short'] = dict(rc=code,limit=n-1,emitted=len(raw),sha256=digest(raw))
    return result


def collect(root,base,group):
    gen = generator(root)
    for key in GROUPS[group]:
        for arm in PINS:
            path = root/(key+'-'+arm+'.json')
            if path.exists():
                continue
            z = row(root,base,gen,key,arm)
            path.write_text(json.dumps(z,sort_keys=True,separators=(',',':'))+'\n')
            print(key,arm,z['file']['route'],z['file']['stored'],z['file'].get('buffer_equal'),
                  z.get('pipe',{}).get('stored'),z.get('pipe',{}).get('inner_equal'),flush=True)


def audit(root,merge=False):
    generate = generator(root)
    meta = json.loads((root/'binaries.json').read_text())
    check(meta['panel_blob']==PANEL and meta['driver']==digest((HERE/'fd.c').read_bytes()),'provenance')
    lineage = json.loads((HERE.parent/'a/lineage.json').read_text())
    check(set(meta['builds'])==set(PINS),'arm list')
    for arm,v in meta['builds'].items():
        if not merge:
            check(v['library']==lineage['systems'][arm]['files']['build/libkolmo.a'],'stock library drift')
        check(v['pin']==PINS[arm] and (not merge or v['exe']==digest((root/arm).read_bytes())), 'build')
    plan = [(key,a) for group in GROUPS.values() for key in group for a in PINS]
    path = root/'paths.jsonl'
    if merge:
        path.write_text(''.join((root/(key+'-'+a+'.json')).read_text() for key,a in plan))
    rows = [json.loads(row) for row in path.read_text().splitlines()]
    check([(r['key'],r['arm']) for r in rows]==plan,'coverage')
    readers = 0
    for r in rows:
        key,n = r['key'],r['n']
        seed,data = generate(key)
        check((seed,len(data),digest(data),1,GIB)==(r['seed'],n,r['source'],r['t'],r['mem']),'source')
        del data
        large = key=='s3zeros'
        check(r['level']==(1 if large else 9),'level')
        for mode in (['file'] if large else ['file','pipe']):
            obj = r[mode]
            check(obj['readers']=={a:r['source'] for a in PINS},'reader')
            readers += len(PINS)
            if key=='events':
                test = obj['memory_tests']
                check(test['exact']['rc']==n and test['exact']['sha256']==r['source'] and
                      test['short']['rc']==-12 and not test['short']['emitted'], 'memory')
        if large:
            check(n>64*MIB,'S3 boundary')
            continue
        b,f,p = r['buffer'],r['file'],r['pipe']
        check(f['buffer_equal'] and b['wire']==f['wire'] and b['stored']==f['stored'] and b['cap']==2*n+4096,'parity')
        frames = p['frames']
        check(20+8*len(frames)==p['overhead']==p['stored']-sum(z['stored'] for z in frames),'frame cost')
        check(sum(z['n'] for z in frames)==n and len(frames)==(n+MIB-1)//MIB,'segments')
        if len(frames)==1:
            check(p['inner_equal'] and frames[0]['wire']==b['wire'],'inner')
        if key in ('events','crossing'):
            short = p['output_short']
            check(short['limit']==n-1 and short['rc']==-7 and short['emitted']==(MIB if key=='crossing' else 0),'limit')
    for key in set(x for x,_ in plan):
        match = [row for row in rows if row['key']==key]
        if key!='empty':
            check(len({row['file']['stored'] for row in match})==1,'stock byte count')
        if key!='s3zeros':
            check(len({row['pipe']['stored'] for row in match})==1,'stock stream byte count')
    check(readers==153,'read count')
    print(len(rows),'input-system pairs,',readers,'regular file and stream reader checks')


if __name__=='__main__':
    cmd = sys.argv[1]
    root = Path(sys.argv[2]).resolve() if len(sys.argv)>2 else HERE
    if cmd in ('build','inventory'):
        prepare(root,Path(sys.argv[3]).resolve(),cmd=='build')
    elif cmd in GROUPS:
        collect(root,Path(sys.argv[3]),cmd)
    elif cmd in ('merge','verify'):
        audit(root,cmd=='merge')
    else:
        raise ValueError(cmd)
