"""Build public controls and an isolated fast-parser overlay. No input generation."""
# SPDX-License-Identifier: Apache-2.0
import json,hashlib,subprocess,sys
from pathlib import Path
HOME=Path(__file__).resolve().parent
ROOT=HOME.parents[3]
def digest(b):
    return hashlib.sha256(b).hexdigest()

def compact(src):
    # Reuse the exact hash, match acceptance and offset updates with narrower storage.
    start=src.index('static size_t kz_parse_dfast(')
    loop=src.index('    const uint8_t *ie = in + n;',start)
    end=src.index('\n    }\n',loop)+7
    body=src[loop:end]
    assert digest(body.encode())=='8336c231db56f76bbec6736ce9560375682a04ed98108cc9e68877cac5200584'
    name='kz_e16'
    sig=src[start:src.index('\n',start)].replace('kz_parse_dfast',name)
    f=sig+"""
    if (n>65536 || hl<16 || hl>17 || hs!=hl-1) abort();
    e_choice();
    size_t nlong=(size_t)1<<hl, nshort=(size_t)1<<hs;
    uint16_t *tl=calloc(nlong+nshort,sizeof(*tl));
    if(!tl){ *err=1; return 0; }
    uint16_t *ts=tl+nlong;
    size_t ns=0;
"""+body+"""    free(tl);
    *anchor_out=anchor;
    *err=0;
    return ns;
}
"""
    call='kz_parse_dfast(in, n, LV->hlog, LV->clog, LV->skip, 4, S, &anchor, &err)'
    old=': level <= 3 ? '+call
    assert src.count(old)==1
    extra=': v2 && level >= 1 && level <= 2 && n <= 65536 ? '+call.replace('kz_parse_dfast',name)+'\n              '
    return (src[:start]+f+src[start:]).replace(old,extra+old)

def invoke(argv,cwd):
    return subprocess.run(argv,cwd=cwd,check=True,stdout=subprocess.PIPE).stdout

def build(work):
    profile={'O':['-O2'],'A':['-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer'],'T':['-O1','-g','-fsanitize=thread']}
    work.mkdir(exist_ok=True)
    records={'compiler':invoke(['cc','--version'],ROOT).decode().splitlines()[0],'build':{}}
    pins=json.loads((HOME.parent/'matrix.json').read_text())['pins']
    for pin in ('M','R','R0'):
        for policy in ('stock','slab'):
            for mode,flags in profile.items():
                if mode!='O' and (policy=='stock' or pin!='M'):continue
                case=pin+'-'+policy+'-'+mode
                d=work/case
                d.mkdir(exist_ok=True)
                source={}
                for unit in ('klz','par','krans','khuf'):
                    for ext in ['.c','.h']:
                        path=unit+ext
                        b=invoke(['git','show',pins[pin]+':src/algo/'+path],ROOT)
                        source[path]=digest(b)
                        if policy=='slab' and path=='klz.c': b=compact(b.decode()).encode()
                        (d/path).write_bytes(b)
                for f in ('meter.h','run.c','vectors.h'):
                    (d/f).write_bytes((HOME/f).read_bytes())
                (d/'grant.h').write_bytes((ROOT/'research/native59/phase4g/memory/grant.h').read_bytes())
                opts=['cc','-std=gnu11','-Werror','-Wall','-Wextra','-Wno-missing-field-initializers','-Wno-misleading-indentation','-ffp-contract=off']+flags
                commands=[opts+['-include','meter.h','-c','klz.c','par.c','khuf.c','krans.c'],
                    opts+['-DSLAB='+str(int(policy=='slab')),'-DCACHED='+str(int(pin=='M')),'run.c','klz.o','par.o','khuf.o','krans.o','-lpthread','-o','run']]
                for c in commands:invoke(c,d)
                records['build'][case]={'pin':pins[pin],'upstream':source,'commands':commands,'files':{p.name:digest(p.read_bytes()) for p in sorted(d.iterdir()) if p.suffix in ('.c','.h') or p.name=='run'}}
    (work/'build.json').write_text(json.dumps(records,indent=2,sort_keys=True)+'\n')

if __name__=='__main__':
    if not __debug__:raise RuntimeError('assertions required')
    build(Path(sys.argv[1]).resolve())
