"""Source, toolchain, transitive dependency, object and historical ledger comparison."""
import hashlib
import json
import os
from pathlib import Path
import platform
import sys
from build import PINS, CC, FLAGS, HERE, command, sha
from control import check

REVIEW = ['src/'+s for s in (
    'codecs/bwt.c codecs/bwt_stream.c codecs/bwt_stream.h algo/lzp.c algo/qlfc.c '
    'algo/qlfc_model.h algo/qlfc_tables.h algo/rangecoder.h algo/sais/sais.c algo/sais/sais.h '
    'algo/par.c algo/par.h').split()]
LEDGER = 'benchmark/ledger/sizes.tsv'
META = ['Makefile','experimental.mk', LEDGER]
NAMES = ['KOLMO_BWT_', 'KOLMO_ECO_TEXT', 'KOLMO_NEON', 'KOLMO_KLZMA_STRONG',
         'KOLMO_STRONG_SHUF_', 'KOLMO_MAX_SMALL_BLOCK', 'KOLMO_T_REBUILD',
         'KOLMO_PDF_GATE', 'KOLMO_PDF_MIN', 'KOLMO_PDF_MODES','KOLMO_SRB_MODES',
         'KOLMO_NO_ASM', 'KOLMO_GPU', 'KOLMO_LEVEL_', 'TBL_SLACK', 'KOLMO_BIG_MIN',
         '__ARM_NEON ', '__ARM_FEATURE_CRC32', '__AVX2__', '__aarch64__', '__x86_64__']


def inventory(pin, base):
    rows = command('git','ls-tree','-r',pin,'--','src',*META)
    source = {}
    ledger = command('git','show',pin+':'+LEDGER)
    for row in rows.decode().splitlines():
        mode,typ,blob,path = row.split()
        data = ledger if path == LEDGER else (base/path).read_bytes()
        actual = hashlib.sha1(b'blob %d\0'%len(data) + data).hexdigest()
        check(typ == 'blob' and actual == blob, path)
        source[path] = [blob,sha(data)]
    sizes = {}
    for row in ledger.decode().splitlines():
        if row and row[0] != '#':
            kind,name,setting,size,digest = row.split('\t')
            key = (kind,name,setting)
            check(key not in sizes, key)
            sizes[key] = (int(size),digest)
    return source,sizes


def dependencies(p, src, flags):
    raw = command(CC,*flags,'-MM',src,cwd=p)
    paths = raw.decode().split(':',1)[1].replace('\\\n',' ').split()
    return sorted(set(os.path.normpath(v) for v in paths if v.startswith('src/')))


def evidence(p, pin, src):
    def read(path):
        return (p/path).read_text().splitlines()
    check(read('.commit') == [pin], 'pin')
    check((p/'driver.c').read_bytes() == (HERE/'driver.c').read_bytes(), 'adapter')
    cmds = read('commands.txt')
    paths = ['build/libkolmo.a','trace/trace.o','clean','diagnostic','driver.c','trace/src/codecs/codec.c']
    edges = {}
    for line in cmds:
        parts = line.split()
        if parts[0] != CC:
            continue
        tu = parts[parts.index('-c')+1]
        paths.append(parts[parts.index('-o')+1])
        flags = parts[1:parts.index('-c')]
        if tu in REVIEW or tu == 'src/kolmo.c':
            edges[tu] = dependencies(p,tu,flags)
    closure = sorted(set().union(*(edges[k] for k in edges if k in REVIEW)))
    check(all(v in src for v in closure) and 'src/algo/bigmem.h' in closure, 'closure')
    check(set(REVIEW) <= set(closure+edges['src/kolmo.c']), 'missing review dependency')
    macro = command(CC,*FLAGS,'-Isrc','-dM','-E','src/kolmo.c',cwd=p)
    extract = [v for v in macro.decode().splitlines() if v[8:].startswith(tuple(NAMES))]
    expanded = command(CC,*FLAGS,'-Isrc','-E','-P','-x','c','-',cwd=p,
                       data=b'#include "codecs/bwt_stream.h"\nKOLMO_BWT_DEFAULTS\n').decode().strip().splitlines()[-1]
    info = json.loads(command('./clean','probe',cwd=p))
    check(info['bwt'] == [17,96,2,0,4194304,0], 'BWT defaults')
    check(info == json.loads(command('./diagnostic','probe',cwd=p)), 'diagnostic drift')
    return dict(pin=pin, tree=command('git','rev-parse',pin+'^{tree}').decode().strip(),
                invocation=['make -j1 CC=cc build/libkolmo.a'], make_output=cmds,
                trace_overlay=read('trace.txt'), link=read('link.txt'),
                files={name:sha((p/name).read_bytes()) for name in paths},
                dependencies=edges, direct18_inputs=closure, macros=extract, macro_sha256=sha(macro),
                expansion=expanded, probe=info)


def main(out):
    sources,sizes,build = {},{},{}
    for k,pin in PINS.items():
        sources[k],sizes[k] = inventory(pin,out/k)
        build[k] = evidence(out/k,pin,sources[k])
    paths = sorted(set().union(*sources.values()))
    same = lambda p: len({sources[k][p][0] for k in PINS}) == 1
    check(all(same(p) for p in REVIEW), 'review delta')
    diffs = {}
    for a,b in [('R','M'),('R0','R')]:
        x,y = sizes[a],sizes[b]
        shared = sorted(x.keys() & y.keys())
        changes = [[*key,*x[key],*y[key]] for key in shared if x[key]!=y[key]]
        diffs[a+'_to_'+b] = dict(
            src=[p for p in paths if p.startswith('src/') and sources[a].get(p)!=sources[b].get(p)],
            primitive=[p for p in sorted(set(build[a]['direct18_inputs']+build[b]['direct18_inputs']))
                       if sources[a].get(p)!=sources[b].get(p)],
            ledger=dict(shared=len(shared), identical=len(shared)-len(changes), changes=changes,
                        added=len(y.keys()-x.keys()), removed=len(x.keys()-y.keys())))
    rm = diffs['R_to_M']
    check((len(rm['src']),rm['ledger']['shared'],rm['ledger']['identical'],rm['ledger']['added'])
          == (57,580,567,150), 'history delta')
    paths_tsv = ['path\t'+'\t'.join(k+'_git_blob\t'+k+'_sha256' for k in PINS)]
    for path in paths:
        paths_tsv.append('\t'.join([path]+[v for k in PINS for v in sources[k].get(path,['-','-'])]))
    table = ('\n'.join(paths_tsv)+'\n').encode()
    report = dict(machine=platform.machine(),os=platform.system(),release=platform.release(),
                  python=platform.python_version(),compiler=command(CC,'--version').decode().splitlines(),
                  make=command('make','--version').decode().splitlines()[0], verified_review=REVIEW,
                  probe_level_columns=['level','mode','codec_level','transforms','block_request','floor'],
                  bwt_fields=['lzp_hash','lzp_min','coder','index_log2','min_block','static_pct'],
                  changes_columns=['kind','entry','setting','old_bytes','old_sha256','new_bytes','new_sha256'],
                  paths_tsv_sha256=sha(table), comparisons=diffs, systems=build)
    (out/'paths.tsv').write_bytes(table)
    (out/'lineage.json').write_text(json.dumps(report,sort_keys=True,indent=2)+'\n')
    for key,d in diffs.items():
        print(key,len(d['src']),d['primitive'],len(d['ledger']['changes']))
    for k in PINS:
        print(k,build[k]['files']['clean'],build[k]['expansion'])


if __name__=='__main__':
    main(Path(sys.argv[1]))
