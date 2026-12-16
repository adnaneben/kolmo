"""Generate standalone experimental systems from verified scratch exports."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i/private.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from make import *

def build(d,root,pin,role):
    stock=root/pin
    assert (stock/'.commit').read_text().strip()==PINS[pin]
    assert digest(stock/'build/libkolmo.a')==json.loads((d/(pin+'.json')).read_text())['archive']
    key=role+pin
    src=d/(key+'-src')
    shutil.copytree(stock/'src',src)
    for path in src.rglob('*'):
        if path.is_file():assert digest(path)==digest(stock/'src'/path.relative_to(src))
    main=src/'kolmo.c'
    change(main,'#include "core/trials.c"','#include "integrate.h"\n#include "core/trials.c"')
    objs=(stock/'commands.txt').read_text().split('ar rcs build/libkolmo.a ')[-1].splitlines()[0].split()
    omit=['kolmo.o']
    inc=['-I'+str(src),'-I'+str(HERE),'-DI4_ALT']
    extra=[]
    private=role!='O'
    if private:
        omit+=['lzp.o','qlfc.o','sais.o','bwt_stream.o']
        inc+=['-DI4_PRIVATE','-DI4B_DEPTH=1']
        extra=[H/'b/sort.c',HERE/'b/b.c',HERE/'c/c.c']
        change(main,'#include "codecs/bwt.c"', '''
static const kolmo_codec codec_bwt={C_BWT,"private",NULL,NULL,NULL,NULL};
static const kolmo_codec codec_bwt5={C_BSC5,"disabled",NULL,NULL,NULL,NULL};''')
        change(src/'codecs/codec.h','C_BWT = 18','C_BWT = 50')
        if pin=='M':
            change(src/'core/compress.c',"'C', 'Z', 'N', '1'","'K', 'I', '4', '1'")
        for name in ['core/compress.c','core/decode.c','api/features.c','transforms/graph_typed.c']:
            path=src/name
            if path.exists():path.write_text(path.read_text().replace('"CZN1"','"KI41"'))
        for file in ['blocks.c','trials.c','decode.c']:
            path=src/'core'/file
            path.write_text(path.read_text().replace('codec_compress(','i4_top(')
                            .replace('codec_decompress(','i4_read('))
        if role=='I':
            change(src/'core/blocks.c','kg_encode_img8(xp, C_BWT, 9,','kg_encode_img8(xp, R_LZH, 9,')
        mem=src/'core/memneed.c'
        change(mem,'case C_BWT: case C_BSC5: return 6 * n + 8 * KMEM_MIB;',
               'case C_BWT: case C_BSC5: return 13 * (n < (2u<<20) ? n : (2u<<20)) + 8 * KMEM_MIB;')
        change(mem,'case C_BWT: case C_BSC5: return base + 5 * slack + 4 * KMEM_MIB;',
               'case C_BWT: case C_BSC5: return base + 5 * slack + 8 * KMEM_MIB;')
    objects=[stock/o for o in objs if Path(o).name not in omit]
    assert len(objects)+len(omit)==len(objs)
    record=dict(pin=PINS[pin],omitted=omit,objects={p.name:digest(p) for p in objects})
    for mode in (['clean','scalar','trace'] if private else ['clean','trace']):
        if mode=='trace':
            trace(src)
            inc+=['-DI4_LOG']
        target=d/(key+'-'+mode)
        record[mode]=shared(target,scalar() if mode=='scalar' else FLAGS,
                    [HERE/'service.c',main,*objects,*extra],inc)
        if private:
            sym=run('nm',str(target)).decode()
            bad=['libsais','kolmo_bwt_','kolmo_qlfc','kolmo_lzp','kolmo_sais_unbwt']
            assert not any(s in sym for s in bad)
            assert all(s+'_dec' in sym for s in ('h4b','h4e','i4c'))
            record[mode]['absent']=bad
    save(d,root,key,record)
    print(key,flush=True)

if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    for key in sys.argv[3:]:
        build(Path(sys.argv[1]),Path(sys.argv[2]),key[1:],key[0])
