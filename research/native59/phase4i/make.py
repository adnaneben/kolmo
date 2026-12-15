"""Link private research libraries against identified unmodified stock objects."""
# SPDX-License-Identifier: Apache-2.0
import json, os, platform, shutil, subprocess, sys, hashlib
from pathlib import Path
HERE=Path(__file__).resolve().parent
H=HERE.parent/'phase4h'
sys.path.insert(0,str(H/'a'))
from build import PINS, FLAGS, ENV
def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
def change(file,old,new):
    s=file.read_text()
    assert s.count(old)==1,(file,old,s.count(old))
    file.write_text(s.replace(old,new))
def run(*args,cwd=None):
    return subprocess.check_output(args,cwd=cwd,env=ENV)
def shared(out,flags,inputs,includes=()):
    warnings=['-Wall','-Wextra','-Werror'] if not any(Path(p).name=='kolmo.c' for p in inputs) else []
    cmd=['cc',*flags,*warnings,'-dynamiclib' if platform.system()=='Darwin' else '-shared',
         '-fPIC',*includes,*map(str,inputs),'-lm','-lpthread','-o',str(out)]
    run(*cmd)
    return dict(sha=digest(out),command=' '.join(cmd))
def scalar():
    return ['-O2','-ffp-contract=off']+(['-fno-vectorize','-fno-slp-vectorize'] if
        b'clang' in run('cc','--version').lower() else ['-fno-tree-vectorize'])
def trace(src):
    main=src/'kolmo.c'
    main.write_text('#include <stddef.h>\nextern void i4_log(int,size_t,size_t,size_t,int);\n'+main.read_text())
    change(src/'codecs/codec.c','return c && c->compress ? c->compress(x, level, in, n, out, cap) : 0;',
      'size_t z4i=c && c->compress ? c->compress(x, level, in, n, out, cap) : 0; i4_log(codec,n,z4i,cap,level); return z4i;')
    change(src/'core/blocks.c','if (kz && kz < cur) {','i4_log(C_KIMG,len,kz,J->slot,0); if (kz && kz < cur) {')
    change(src/'core/blocks.c','if (ci < 0) break;', 'if (ci < 0) break; i4_log(900,0,0,0,0);')
def stock(d,root,pin):
    a=root/pin
    assert (a/'.commit').read_text().strip()==PINS[pin]
    # Prove each source before reusing a development export.
    for item in run('git','ls-tree','-r',PINS[pin],'--','src').decode().splitlines():
        meta,name=item.split('\t',1)
        x=(a/name).read_bytes()
        assert hashlib.sha1(b'blob '+str(len(x)).encode()+b'\0'+x).hexdigest()==meta.split()[-1],name
    inc=['-I'+str(a/'src')]
    lib=a/'build/libkolmo.a'
    record={'pin':PINS[pin],'archive':digest(lib),'compiler':run('cc','--version').decode()}
    for role in ('clean','trace'):
        out=d/(pin+'-'+role)
        files=[HERE/'service.c']
        if role=='trace':
            path=d/(pin+'-tap')
            shutil.copytree(a/'src',path)
            trace(path)
            files+=[path/'kolmo.c']
            inc=['-I'+str(path)]
        record[role]=shared(out,FLAGS,[*files,lib],inc)
    return record
def direct(d):
    results={}
    for name,src,extra in [('E0',H/'e/e.c',[]),('E1',HERE/'b/b.c',['-DI4B_DEPTH=1']),
        ('E2',HERE/'b/b.c',['-DI4B_DEPTH=8']),('C',HERE/'c/c.c',[]),
        ('C0',HERE/'c/c.c',['-DI4C_NO_MODAL']),('B',H/'b/sort.c',[])]:
        for suffix,flags in [('',FLAGS),('-scalar',scalar())]:
            results[name+suffix]=shared(d/(name+suffix),flags+extra,[src])
    return results
def save(d,root,label,record):
    encoded=json.dumps(record,indent=2,sort_keys=True)
    for a,b in [(str(HERE.parent),'$research'),(str(root),'$stock'),(str(d),'$lab')]:
        encoded=encoded.replace(a,b)
    (d/(label+'.json')).write_text(encoded+'\n')
if __name__=='__main__':
    if not __debug__: raise RuntimeError('assertions required')
    d,a=map(Path,sys.argv[1:3])
    d.mkdir(exist_ok=True)
    for what in sys.argv[3:] or ['direct',*PINS]:
        save(d,a,what,direct(d) if what=='direct' else stock(d,a,what))
