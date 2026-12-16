"""Construct a read-only comparison manifest, without scheduling or timing any cell."""
from pathlib import Path
import csv
import hashlib
import subprocess
import sys

PIN = {'main':'8e2d15029a09eebb9060f473a774c944774304c8',
       'bridge':'26f05d49effd58661d66f21ab6c4b6599e680aeb'}
FROZEN = '189f637392c3a23ee45e6ba3f54c48ef11b15787'

def check(ok, context):
    if not ok: raise ValueError(context)

def digest(b):
    return hashlib.sha256(b).hexdigest()

def sha(path):
    return digest(path.read_bytes())

def rows(path, sep):
    with path.open() as f:
        return list(csv.DictReader(f, delimiter=sep))

def verify_sources(pkg):
    names=[]
    for line in (pkg/'source.sha256').read_text().splitlines():
        h, path = line.split('  ', 1)
        repo, file = path.split('/',1)
        names.append((h,PIN[repo]+':'+file))
    proc = subprocess.Popen(['git','cat-file','--batch'],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
    try:
        for h,key in names:
            proc.stdin.write((key+'\n').encode())
            proc.stdin.flush()
            _, kind, size = proc.stdout.readline().split()
            check(kind==b'blob' and digest(proc.stdout.read(int(size)))==h,key)
            check(proc.stdout.read(1)==b'\n', 'blob terminator')
    finally:
        proc.stdin.close()
        proc.wait()
    check(proc.returncode==0 and len(names)==229, 'source pin count')

def main(root):
    pkg = root/'package'
    check(sha(pkg/'SHA256SUMS')=='8b50bfaf6697b4eba9130e26be4d03470ce9585477cb918ec3ada4f370c9bf33','package')
    check(sha(root/'inputs.sha256')=='51b912427e8d34f89d6ef0fee3cd834d445e8f05fcd2408c980c5ffcf6482f7e','inputs')
    check(sha(root/'s58.tsv')=='39879620b0dc5909ed1a01cdd3a9251993a6d72d5f37b3a80b686ae1d8b0c77c','s58')
    check(sha(root/'preflight.csv')=='9d1d10469c8304387005f8704ab0cc29e3008531f2fed2d53b1c7b5c22373c86','preflight')
    for d,file in [(pkg,'SHA256SUMS'),(pkg,'binaries.sha256'),(root,'inputs.sha256')]:
        subprocess.run(['shasum','-a','256','-c',file],cwd=d,check=True,stdout=subprocess.DEVNULL)
    verify_sources(pkg)
    for a in ('A','M','C'):
        check(sha(pkg/('p4x-'+a))==sha(pkg/('p4x-'+a+'2')),a)
    for a in ['A','A2','H','M','M2','C','C2']:
        want = FROZEN if a[0] in 'AH' else PIN['bridge']
        check((pkg/('p4x-'+a+'.commit')).read_text().strip()==want,a)
    check((pkg/'main-cli.commit').read_text().strip()==PIN['main'],'main')
    check(sha(pkg/'p4x-H')=='bef90ba750bcbaaa5d66889748081f13b7c0fa65b8bcf436ff02a8fbed495cf2','H')
    ref = {x['raw']:x for x in rows(root/'s58.tsv','\t')}
    seen=set()
    data=[]
    for x in rows(root/'preflight.csv',','):
        k=x['raw']
        s=ref[k]
        check(k not in seen and s['case']==x['case'] and s['H_bytes']==x['H'],k)
        check(sha(root/k)==x['raw_sha256']==s['raw_sha256'],k)
        seen.add(k)
        # Changed 2026-12-16 (review note C157-5): eligibility comes only from the recorded
        # codec-18 return code; it was also tied to the name 5.bin. cells.tsv predates this.
        eligible=x['C_rc']!='-3'
        check(not eligible or x['C']==x['C_rc'],k)
        data.append([k,x['case'],s['n'],s['raw_sha256'],x['H'],s['H_sha256'],
                     x['M'],x['M_sha256'],x['C'],x['C_sha256'],x['C_rc'],
                     'H M M2 C C2' if eligible else 'H M M2'])
    check(len(seen)==len(ref)==8,'unexpected input coverage')
    out=csv.writer(sys.stdout,delimiter='\t',lineterminator='\n')
    out.writerow('raw case n raw_sha256 H_bytes H_sha256 M_bytes M_sha256 C_bytes C_sha256 C_rc arms'.split())
    out.writerows(data)

if __name__=='__main__':
    main(Path(sys.argv[1]))
