"""Only existing D source bytes and prefixes, testing the gate by itself."""
# SPDX-License-Identifier: Apache-2.0
import json
import subprocess
import sys
from pathlib import Path
from panel import HERE
from collect import h, probe
from bridge import ENV,sha

def boundaries(d):
    flags=['-std=c11','-O1','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
           '-fno-sanitize-recover=all','-fno-omit-frame-pointer']
    exe=d/'boundary'
    subprocess.run(['cc',*flags,str(HERE/'boundary.c'),'-o',str(exe)],check=True,env=ENV)
    report={'flags':flags,'binary':sha(exe),'gate':sha(HERE/'gate.h'),'rows':[]}
    for k,size,digest in json.loads((d/'panel.json').read_text())['sources']:
        source=(d/(k+'.src')).read_bytes()
        assert len(source)==size and h(source)==digest
        for n in sorted({size,*([0,1,8191,8192,8193] if k=='absence' else [])}):
            part=source[:n]
            assert len(part)==n
            run=subprocess.run([str(exe),str(n)],input=part,capture_output=True,check=True,env=ENV)
            assert not run.stderr
            counts=probe(part) if n>=8192 else [0,0,0]
            p,s,l=counts
            expected=counts+[int(10*p>=9*4096 and 10*s>=4096 and 10*l<=3*s)]
            assert list(map(int,run.stdout.split()))==expected
            report['rows'].append([k,n,h(part),*expected])
    (HERE/'boundaries.json').write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':
    if not __debug__:raise RuntimeError('assertions required')
    boundaries(Path(sys.argv[1]))
