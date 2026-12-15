"""Pin-exact controls + clock-free CLI diagnostic. Run from repository root via guard."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import json
from pathlib import Path
import re
import shlex
import sys

HERE = Path(__file__).resolve().parent
H = HERE.parents[2] / 'phase4h' / 'a'
sys.path.insert(0, str(H))
import build as stock
import inventory

# Keep the old clean/diagnostic one-shot control service. The private 4H replacement
# adapter is not built. These overlays are only for the CLI handling checks.
ENTRY = 'int main(int argc, char **argv) {'
QOS = '''#ifdef __APPLE__
#include <pthread/qos.h>
#endif
''' + ENTRY + '''
#ifdef __APPLE__
    if (pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0) ||
        qos_class_self() != QOS_CLASS_BACKGROUND) return 9;
#endif
    if (argc >= 2 && !strcmp(argv[1], "calibrate")) return 2;
'''
TRACE = r'''    if (o.op == OP_COMPRESS)
        fprintf(stderr, "p4i: %d %d %d %u %d %llu\n", (int)o.P.mode, o.P.level,
                o.P.threads, (unsigned)o.P.block, o.P.transforms,
                (unsigned long long)o.P.mem_limit);
'''


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def cli(p):
    # Exact CLI is linked for provenance, never invoked. The diagnostic uses
    # the same library and compiler options and records the effective option
    # request before normalization, including on R/R0 without -vvv support.
    line = stock.command('make', '-j1', 'CC=cc', 'build/kolmo', cwd=p).decode().strip()
    if line.count('\n') or 'src/cli/cli.c' not in line:
        raise ValueError(line)
    cmd = shlex.split(line)
    files = ['build/kolmo', 'src/cli/cli.c', 'src/cli/features.c']
    for filename, timer in zip(files[1:], ('now_s', 'fc_now')):
        data = (p/filename).read_text()
        data, n = re.subn(r'static double '+timer+r'\(void\) \{ [^}]*clock_gettime[^}]*\}',
                          'static double '+timer+'(void) { return 0; }', data)
        if n != 1 or 'clock_gettime(' in data:
            raise ValueError(filename)
        if timer == 'now_s':
            hook = '    /* combinations */'
            if data.count(hook) != 1 or data.count(ENTRY) != 1:
                raise ValueError('CLI parameter hook')
            data = data.replace(ENTRY, QOS).replace(hook, TRACE + hook)
        dest = 'trace/' + filename
        (p/dest).write_text(data)
        cmd[cmd.index(filename)] = dest
    cmd[cmd.index('build/kolmo')] = 'untimed'
    stock.command(*cmd, cwd=p)
    files += ['trace/src/cli/cli.c', 'trace/src/cli/features.c', 'untimed']
    return {'stock_link': line, 'diagnostic_link': cmd, 'files': {f:digest(p/f) for f in files}}


def main(out):
    if not out.is_absolute():
        raise ValueError('fresh absolute scratch directory required')
    out.mkdir(exist_ok=True)
    if any(out.iterdir()):
        raise ValueError('scratch must be empty')
    receipt = {'pins':stock.PINS, 'helper_sha256':{
        q.name:digest(q) for q in [Path(__file__), H/'driver.c', H/'build.py', H/'inventory.py', H/'control.py']}}
    for key in stock.PINS:
        for action in (stock.library, stock.trace, stock.link):
            action(out, key)
        receipt[key] = cli(out/key)
        print(key, 'ready', flush=True)
    inventory.main(out)
    lineage = json.loads((out/'lineage.json').read_text())
    prior = json.loads((H/'lineage.json').read_text())
    if (out/'paths.tsv').read_bytes() != (H/'paths.tsv').read_bytes():
        raise ValueError('source drift')
    receipt['source_sha256'] = digest(out/'paths.tsv')
    receipt['platform'] = {k:lineage[k] for k in ('machine','os','release','python','compiler','make')}
    for key, arm in lineage['systems'].items():
        if arm['pin'] != stock.PINS[key] or arm['probe'] != prior['systems'][key]['probe']:
            raise ValueError('pin or effective setting drift')
        receipt[key]['stock'] = arm
        p = out/key
        (p/'SHA256SUMS').write_text(''.join(
            digest(p/f)+'  '+f+'\n' for f in ('clean', 'diagnostic', 'build/kolmo','build/libkolmo.a','untimed')))
    (out/'build.json').write_text(json.dumps(receipt, sort_keys=True, indent=2) + '\n')


if __name__ == '__main__':
    main(Path(sys.argv[1]))
