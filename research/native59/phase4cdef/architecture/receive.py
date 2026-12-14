"""Check a specified set of genuine producers. No local frame stands in for a peer."""
from pathlib import Path
import csv, hashlib, os, platform, subprocess, sys, tempfile

here = Path(__file__).resolve().parents[1]
root = here.parents[2]
sys.path.insert(0,str(here))
import peers

N4 = '569061161275d4bf40fb8d5a78e2804c9eec4867'
BUNDLE = 'dd2d72432efb044e5109c7dee516db44dd703b7976c436fbcd24a4525dc8c821'
SETS = {'linux':{'Linux-arm64','Linux-x86_64'},'apple':{'Darwin-arm64'}}

def require(condition, why):
    if not condition:
        raise ValueError(why)

def verify_x4(directory, work, read):
    manifest = here/'evidence/peers.csv'
    require((directory/'frames.csv').read_bytes()==manifest.read_bytes(),'manifest mismatch')
    with manifest.open() as f:
        rows = list(csv.DictReader(f))
    samples = list(peers.samples())
    require(len(rows)==len(samples)==12,'fixture count')
    for (name,raw,method),row in zip(samples,rows):
        require(row['sample']==name and row['requested']==method and
                row['sha256']==peers.sha(raw) and int(row['raw'])==len(raw),name)
        frame = directory/(name+'.p4x')
        content = frame.read_bytes()
        require(int(row['frame'])==len(content) and row['frame_sha256']==peers.sha(content),name)
        if read:
            path = work/'raw'
            path.write_bytes(raw)
            for t in (1,4,10):
                peers.invoke('full','read',str(t),path,frame)
                local = work/'reencoded'
                peers.invoke('full',method,str(t),path,local)
                require(local.read_bytes()==content,(name,t,'re-encode mismatch'))
            peers.invoke('ref','read','1',path,frame)

def verify_n4(directory):
    pin,machine=(directory/'origin.txt').read_text().strip().split()
    require(pin==N4,'N4 revision mismatch')
    for mode in ('native','scalar'):
        data=(directory/(mode+'.n4')).read_bytes()
        require(hashlib.sha256(data).hexdigest()==BUNDLE,'N4 bundle mismatch')
    return machine

def receive(group, dirs, read):
    expected=SETS[group]
    require(len(dirs)==len(expected),'missing or extra producer')
    with tempfile.TemporaryDirectory() as d:
        found=set()
        for peer in dirs:
            machine=verify_n4(peer/'n4')
            require(machine in expected-found,'duplicate or unexpected producer')
            found.add(machine)
            verify_x4(peer/'x4',Path(d),read)
            print('P4X1 read and re-encode T1/4/10' if read else 'Manifest only',
                  machine, '12 fixtures, pinned N4 digests verified',flush=True)
        require(found==expected,'producer coverage')

if __name__=='__main__':
    mode,group,*dirs=sys.argv[1:]
    require(mode in ('read','manifest'),'unknown mode')
    receive(group,list(map(Path,dirs)),mode=='read')
