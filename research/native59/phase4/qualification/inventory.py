#!/usr/bin/env python3
"""Read-only provenance inventory. Use tracked blobs rather than an active checkout."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import tarfile
import zipfile

PIN = '8e2d15029a09eebb9060f473a774c944774304c8'
LANGS = ('python','rust')
BASE = {'algo/lzp.c','algo/qlfc.c','algo/qlfc_model.h','algo/qlfc_tables.h',
        'algo/rangecoder.h','codecs/bwt.c','codecs/bwt_stream.c'}
HEADERS = {'algo/lzp.h','algo/qlfc.h','codecs/bwt_stream.h'}
METAL = {'arch/metal/cubwt_metal.c','arch/metal/sa.metal','arch/metal/sa_metal.m',
         'arch/metal/metal.h','core/hetero.c'}
MARK = re.compile(rb'libsais|libbsc|bsc_|Grebnov|cubwt|kolmo_sais',re.I)
SUFFIXES = BASE | HEADERS | {'algo/sais/sais.c','algo/sais/sais.h'}

def git(*args):
    return subprocess.check_output(['git',*args])

def tree(rev):
    data=git('ls-tree','-rz','--full-tree',rev,'--',':(top)src',':(top)bindings')
    return {path.decode():attrs.split()[2].decode()
            for row in data.split(b'\0') if row
            for attrs,path in [row.split(b'\t',1)]}

def classification(path):
    if path in BASE: return 'libbsc-listed'
    if path in HEADERS: return 'libbsc-header'
    if path.startswith('algo/sais/'):
        return 'libsais' if path.endswith(('.c','.h')) else 'libsais-record'
    if path in METAL: return 'metal-review'
    if path=='algo/kbz2.c': return 'rebuild-consumer'
    return 'reference'

def source(rev):
    rev=git('rev-parse','--verify',rev+'^{commit}').decode().strip()
    blobs=tree(rev)
    core={p[4:]:v for p,v in blobs.items() if p.startswith('src/')}
    assert core
    mirrors={lang:{p[len(prefix):]:v for p,v in blobs.items() if p.startswith(prefix)}
             for lang in LANGS for prefix in [f'bindings/{lang}/native/src/']}
    expected={p:v for p,v in core.items()
              if not p.startswith('experimental/') or Path(p).name.startswith('frontier_')}
    diff={lang:sum(expected.get(p)!=mirror.get(p) for p in set(expected)|set(mirror))
          for lang,mirror in mirrors.items()}
    print(f'# commit={rev} core={len(core)} expected_mirror={len(expected)}',
          *(f'{lang}={len(mirrors[lang])} {lang}_mismatch={diff[lang]}' for lang in LANGS))
    print('class','relative_path','src_blob','python_blob','rust_blob','line_hits',sep='\t')
    try:
        hits=git('grep','--full-name','-inE',MARK.pattern.decode(),rev,'--',':(top)src')
    except subprocess.CalledProcessError as err:
        if err.returncode!=1: raise
        hits=b''
    lines={}
    for row in hits.splitlines():
        _,path,num,_=row.split(b':',3)
        lines.setdefault(path[4:].decode(),[]).append(num.decode())
    for path in sorted(set(lines) | {p for p in core if classification(p)!='reference'}):
        print(classification(path),path,core[path],
              *(mirrors[lang].get(path,'MISSING') for lang in LANGS),
              ','.join(lines.get(path,[])) or '-',sep='\t')

def archive_entries(path):
    # Never extract or execute package contents. Skip links.
    if path.suffix=='.whl':
        with zipfile.ZipFile(path) as z:
            for entry in z.infolist():
                if not entry.is_dir():
                    yield entry.filename,z.read(entry)
    else:
        with tarfile.open(path,'r:*') as t:
            for entry in t:
                if entry.isfile():
                    with t.extractfile(entry) as f: yield entry.name,f.read()

def packages(paths):
    print('filename','sha256','copies','members','flagged_source_paths','marker_hits',
          'binary_marker_hits','sais_license','notice',sep='\t')
    seen={}
    for f in sorted(set(paths)):
        digest=hashlib.sha256(f.read_bytes()).hexdigest()
        key=(f.name,digest)
        seen.setdefault(key,[]).append(f)
    for (name,digest),copies in sorted(seen.items()):
        members=source_count=marks=binary=license_count=notice=0
        for filename,data in archive_entries(copies[0]):
            members+=1
            source_count+=any(filename.endswith('/src/'+p) or filename=='src/'+p for p in SUFFIXES)
            if MARK.search(data):
                marks+=1
                binary+=filename.endswith(('.so','.dylib','.a','.o','.dll','.pyd','.exe'))
            license_count+=filename.endswith('src/algo/sais/LICENSE')
            notice+=Path(filename).name=='NOTICE'
        print(name,digest,len(copies),members,source_count,marks,binary,license_count,notice,sep='\t')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rev',default=PIN)
    parser.add_argument('archives',type=Path,nargs='*')
    options=parser.parse_args()
    if options.archives: packages(options.archives)
    else: source(options.rev)
