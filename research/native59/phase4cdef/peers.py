"""Determinism and byte-for-byte peer exchange, without measurement."""
import csv, hashlib, os, platform, subprocess, sys, tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[3]
build=root/os.environ.get('P4X_BUILD','build/p4x')
sha=lambda b:hashlib.sha256(b).hexdigest()
workers=[1,2,4,8,10,16]

def samples():
    yield 'empty',b'','on'
    yield 'singleton',b'X','-1'
    yield 'short',bytes(range(63)),'4'
    yield 'binary',hashlib.shake_256(b'kolmo p4x').digest(4099),'safe'
    yield 'column',bytes((i*i//31+i//5)%57 for i in range(9155)),'0'
    yield 'delta',bytes((i//3+i)%256 for i in range(65537)),'4'
    yield 'copy',(bytes(range(251))*319)+b'end','3'
    yield 'mixed',(b'There were three blue boats at the small harbour. 4512 \n'*191),'6'
    yield 'auto',(b'{"warehouse":"east","arrivals":4990,"empty":false}\n'*332),'on'
    yield 'median',bytes((i//5+i//17)&255 for i in range(5111)),'5'
    yield 'multi',bytes(4194305),'1'
    yield 'lanes',bytes(1048579),'0'

def invoke(exe,*args):
    subprocess.run([build/exe,*args],check=True,stdout=subprocess.DEVNULL)

def exchange(tmp,dest,peers):
    dest.mkdir(exist_ok=True,parents=True)
    rows=[]
    for i,(name,data,method) in enumerate(samples()):
        raw=tmp/'raw'
        raw.write_bytes(data)
        frame=dest/(name+'.p4x')
        invoke('ref',method,'1',raw,frame)
        expected=frame.read_bytes()
        for t in workers:
            local=tmp/'local'
            invoke('full',method,str(t),raw,local,*(['audit'] if t==1 else []))
            if local.read_bytes()!=expected: raise ValueError((name,t,'frame mismatch'))
            invoke('ref','read',str(t),raw,local)
        for peer in peers:
            other=peer/frame.name
            invoke('full','read',str(workers[i%6]),raw,other)
            if other.read_bytes()!=expected: raise ValueError((peer,name,'foreign frame mismatch'))
        rows.append([name,len(data),sha(data),method,expected[4]-1,len(expected),sha(expected)])
    manifest=dest/'frames.csv'
    with manifest.open('w') as f:
        writer=csv.writer(f,lineterminator='\n')
        writer.writerow(['sample','raw','sha256','requested','stored','frame','frame_sha256'])
        writer.writerows(rows)
    for p in peers:
        if manifest.read_bytes()!=(p/'frames.csv').read_bytes(): raise ValueError('peer manifest')
    print(platform.system(),platform.machine(),len(rows),'fixtures x',len(workers),'thread counts, peers',len(peers))

if __name__=='__main__':
    paths=list(map(Path,sys.argv[2:]))
    with tempfile.TemporaryDirectory() as t:
        tmp=Path(t)
        if sys.argv[1]=='produce' and len(paths)==1:
            exchange(tmp,paths[0],[])
        elif sys.argv[1]=='consume' and len(paths)==3:
            exchange(tmp,tmp/'frames',paths)
        else:
            raise SystemExit('expected produce DEST or consume X86 ARM MAC')
