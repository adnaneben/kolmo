"""Disposable integration. Require exact source pins and never patch the working tree."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4h/overlay.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import json
import os
from pathlib import Path
import shutil
import sys
from a.build import PINS, FLAGS, command, sha
HERE=Path(__file__).resolve().parent


def change(path, before, after):
    source=path.read_text()
    assert source.count(before)==1, (path,before)
    path.write_text(source.replace(before,after))


def build(d,arm,mode):
    refined=mode.endswith('2')
    w=d/arm/mode
    if refined:
        mode=mode[:-1]
    old=mode=='old'
    stock=d/arm
    assert (stock/'.commit').read_text().strip()==PINS[arm]
    shutil.copytree(stock/'src',w/'src')
    main=w/'src/kolmo.c'
    driver=w/'driver.c'
    shutil.copyfile(HERE/'a/driver.c',driver)
    shutil.copyfile(HERE/'switch.h',w/'src/switch.h')
    change(main,'#include "core/trials.c"','#include "switch.h"\n#include "core/trials.c"')
    change(driver,'int main(','''extern int64_t h4_system(const unsigned char*,size_t,unsigned char*,size_t,const kolmo_params*,int,int);
int main(''')
    change(driver,'kolmo_compress(in, n, out, cap, &p)','h4_system(in,n,out,cap,&p,level,getenv("H4_SELECT")!=NULL)')
    if not old:
        # No historical APIs in the private driver or graph registry.
        s=driver.read_text()
        driver.write_text(s[:s.index('} else if (codec == 18)')]+'} else return 2;\n    '+s[s.index('if (out[cap] !='):])
        change(main,'#include "codecs/bwt.c"', '''
static const kolmo_codec codec_bwt={C_BWT,"lab",NULL,NULL,NULL,NULL};
static const kolmo_codec codec_bwt5={C_BSC5,"off",NULL,NULL,NULL,NULL};''')
        change(w/'src/codecs/codec.h','C_BWT = 18','C_BWT = 50')
        if arm=='M':
            change(w/'src/core/compress.c',"'C', 'Z', 'N', '1'","'K', '4', 'N', '1'")
        for name in ['core/compress.c','core/decode.c','api/features.c','transforms/graph_typed.c']:
            path=w/'src'/name
            if path.exists():
                path.write_text(path.read_text().replace('"CZN1"','"K4N1"'))
        for file in ['blocks.c','trials.c','decode.c']:
            path=w/'src/core'/file
            path.write_text(path.read_text().replace('codec_compress(','h4_top(')
                            .replace('codec_decompress(','h4_read('))
        # Maximum active B input 2 MiB. Charge 13n + fixed margin for
        # metadata, sampling, model and stack. Fit remains governed by the pin.
        mem=w/'src/core/memneed.c'
        change(mem,'case C_BWT: case C_BSC5: return 6 * n + 8 * KMEM_MIB;',
               'case C_BWT: case C_BSC5: return 13 * (n < (2u<<20) ? n : (2u<<20)) + 8 * KMEM_MIB;')
        change(mem,'case C_BWT: case C_BSC5: return base + 5 * slack + 4 * KMEM_MIB;',
               'case C_BWT: case C_BSC5: return base + 5 * slack + 8 * KMEM_MIB;')
    objs=(stock/'commands.txt').read_text().split('ar rcs build/libkolmo.a ')[-1].splitlines()[0].split()
    omit=['kolmo.o']
    extra=[]
    if not old:
        omit+=['lzp.o','qlfc.o','sais.o','bwt_stream.o']
        extra=[str(d/'native'/mode/x) for x in ['b.a','e.a','j.o']]
    objects=[str(stock/o) for o in objs if Path(o).name not in omit]
    assert len(objects)+len(omit)==len(objs)
    flags=(d/'native'/('opt' if old else mode)/'flags').read_text().split()
    assert mode=='portable' or flags==FLAGS
    opts=['-Wl,-dead_strip'] if sys.platform=='darwin' else ['-Wl,--gc-sections']
    rows={}
    for name in (['clean'] if mode=='portable' else ['clean','trace']):
        cmd=['cc',*flags,'-Isrc','-Wall','-Wextra','-ffunction-sections','-fdata-sections']
        if old:
            cmd+=['-DH4_OLD']
        if refined:
            cmd+=['-DH4_COLUMNS']
        if name=='trace':
            cmd+=['-DH4_LOG']
        cmd+=['driver.c','src/kolmo.c',*objects,*extra,'-o',name,*opts,'-lm','-lpthread']
        command(*cmd,cwd=w)
        symbols=command('nm',name,cwd=w).decode()
        forbidden=['libsais','kolmo_bwt_','kolmo_qlfc','kolmo_lzp','kolmo_sais_unbwt']
        if not old:
            assert not any(sym in symbols for sym in forbidden)
            for k in 'bej':
                assert 'h4'+k+'_dec' in symbols
        rows[name]=dict(pin=PINS[arm],command=[i.replace(str(d),'$scratch') for i in cmd],
                        sha256=sha((w/name).read_bytes()),omitted=omit)
    (w/'link.json').write_text(json.dumps(rows,indent=2)+'\n')


if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    for arm in sys.argv[2:] or PINS:
        for mode in ['opt','old','portable','opt2','old2','portable2']:
            build(Path(sys.argv[1]),arm,mode)
