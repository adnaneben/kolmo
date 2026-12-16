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
# The canonical P4X1 envelope (one tag per payload) changed four of the 12
# frames. peers.csv keeps the earlier manifest; this one supersedes it.
MANIFEST = 'evidence/peers-canonical.csv'
# Artefact names come from the workflow, not from the producer's scripts:
# phase4-<matrix os>-<runner.arch>. runner.arch is set by the runner itself.
JOB_OS = {'ubuntu':'Linux','macos':'Darwin'}
JOB_ARCH = {'X64':'x86_64','ARM64':'arm64'}
UNAME = {'Linux-x86_64':'Linux x86_64','Linux-arm64':'Linux aarch64','Darwin-arm64':'Darwin arm64'}
RUNNER_OS = {'Linux':'Linux','Darwin':'macOS'}

def require(condition, why):
    if not condition:
        raise ValueError(why)

def verify_x4(directory, work, read):
    manifest = here/MANIFEST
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

def job_machine(peer):
    """The producer identity the workflow assigned, from the artefact name."""
    name=peer.resolve().name
    require(name.startswith('phase4-'),'artefact name lacks the job identity')
    system,arch=name[len('phase4-'):].split('-')[0],name.rsplit('-',1)[-1]
    require(system in JOB_OS and arch in JOB_ARCH,'unknown producer job '+name)
    return JOB_OS[system]+'-'+JOB_ARCH[arch]

def seal(out):
    """Producer side: hash every file the job wrote into SHA256SUMS."""
    lines = []
    for f in sorted(out.rglob('*')):
        if f.is_file() and f.name != 'SHA256SUMS':
            lines.append('%s  %s\n' % (hashlib.sha256(f.read_bytes()).hexdigest(), f.relative_to(out).as_posix()))
    (out/'SHA256SUMS').write_text(''.join(lines))
    print('producer seal', hashlib.sha256((out/'SHA256SUMS').read_bytes()).hexdigest(), flush=True)

def verify_seal(peer, job):
    """Reader side: the artefact holds exactly the files its producer hashed,
    and the job record the runner exported matches the artefact name."""
    sums = (peer/'SHA256SUMS').read_bytes()
    listed = {}
    for line in sums.decode().splitlines():
        digest, name = line.split('  ', 1)
        listed[name] = digest
    present = {f.relative_to(peer).as_posix() for f in peer.rglob('*')
               if f.is_file() and f.name != 'SHA256SUMS'}
    require(present == set(listed), 'artefact files differ from the producer seal')
    for name, digest in listed.items():
        require(hashlib.sha256((peer/name).read_bytes()).hexdigest() == digest, 'sealed file changed: '+name)
    runner_os, runner_arch, run_id, attempt = (peer/'job.txt').read_text().split()
    system, arch = job.split('-')
    require(runner_os == RUNNER_OS[system] and JOB_ARCH.get(runner_arch) == arch,
            'job record %s %s does not match %s' % (runner_os, runner_arch, job))
    return hashlib.sha256(sums).hexdigest(), run_id, attempt

def receive(group, dirs, read):
    expected=SETS[group]
    require(len(dirs)==len(expected),'missing or extra producer')
    with tempfile.TemporaryDirectory() as d:
        found=set()
        for peer in dirs:
            machine=verify_n4(peer/'n4')
            # The self-reports (origin.txt, cpu.txt) must agree with the job.
            job=job_machine(peer)
            digest,run_id,attempt=verify_seal(peer,job)
            require(machine==job,'producer reports %s but ran as %s' % (machine,job))
            uname=(peer/'cpu.txt').read_text().splitlines()[0].strip()
            require(uname==UNAME[job],'cpu.txt says %s for %s' % (uname,job))
            require(machine in expected-found,'duplicate or unexpected producer')
            found.add(machine)
            verify_x4(peer/'x4',Path(d),read)
            print('P4X1 read and re-encode T1/4/10' if read else 'Manifest only',
                  machine, '12 fixtures, pinned N4 digests verified;',
                  'run', run_id, 'attempt', attempt, 'seal', digest, flush=True)
        require(found==expected,'producer coverage')

if __name__=='__main__':
    if sys.argv[1:2]==['seal'] and len(sys.argv)==3:
        seal(Path(sys.argv[2]))
        sys.exit(0)
    mode,group,*dirs=sys.argv[1:]
    require(mode in ('read','manifest'),'unknown mode')
    receive(group,list(map(Path,dirs)),mode=='read')
