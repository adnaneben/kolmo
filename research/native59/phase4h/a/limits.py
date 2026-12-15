"""One memory-admission witness with fresh source bytes and repeated same-process calls."""
import json
from pathlib import Path
import shutil
import subprocess as sp
import sys

from build import PINS, HERE, CC, FLAGS, ENV, command
from control import check, run, digest
from probes import words


def main(out):
    x = b'Fresh boundaries. ' + words(3400)
    x = x[:16387]
    check(len(x) == 16387,'witness length')
    rows = []
    for arm in PINS:
        p = out / arm
        shutil.copyfile(HERE/'limits.c', p/'limits.c')
        args = [CC,*FLAGS,'-Wall','-Wextra','-Werror','-Isrc','limits.c','build/libkolmo.a',
                '-o','limits','-lpthread','-lm']
        command(*args,cwd=p)
        proc = sp.run(['./limits'], cwd=p, input=x, capture_output=True, check=True, env=ENV)
        half,below,floor,need,short = map(int,proc.stderr.split())
        f = proc.stdout
        same,raw,info = run(out,arm,x,9,1)
        check(same == f and raw == x and info['declared'] == need, 'fresh vs retained')
        rows.append(dict(arm=arm,n=len(x),bytes=len(f),command=' '.join(args),
                         binary=digest((p/'limits').read_bytes()),source=digest((p/'limits.c').read_bytes()),
                         input_sha256=digest(x),frame_sha256=digest(f),half_gib=half,floor_less_one=below,
                         floor=floor,need=need,need_less_one=short,**info))
        print(arm, len(f), half,below,floor,need,short,info['route'])
    (out/'limits.jsonl').write_text(''.join(json.dumps(r,separators=(',',':'),sort_keys=True)+'\n' for r in rows))


if __name__=='__main__':
    main(Path(sys.argv[1]))
