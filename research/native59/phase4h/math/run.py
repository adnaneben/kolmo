"""Preregistered fit rows only. Run via check.sh."""
from hashlib import sha256
from pathlib import Path
from subprocess import check_output
import csv
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import panel


def digest(data):
    return sha256(data).hexdigest()


def require(ok):
    if not ok:
        raise ValueError("fit diagnostic verification failed")


require(digest(Path(panel.__file__).read_bytes()) ==
        "6fa80ef03273e0155e11e06f943c804a10cc38859b9fcf52d25ae31f60e59777")
models = ['KT0', 'KT1', 'backoff', 'tree']
fields = ['n', 'H0_bits', 'H1_bits', 'H2_bits']
for scope in ['online', 'held']:
    for m in models:
        fields += [f'{scope}_{m}_{v}' for v in ['bits', 'brier', 'ece']]
    fields += [f'{scope}_{v}' for v in ['qKT1_bits', 'WB_bits', 'escapes', 'escape_bits']]
fields += [f'start_{m}_bits' for m in models]
fields += ('len4_7 len8_31 len32_255 len256 dist1_16 dist17_256 dist257_65536 '
           'dist65537plus capped KT1_valid_bits KT1_B').split()
out = csv.writer(sys.stdout, lineterminator='\n')
out.writerow(['family', 'seed', 'input_sha', *fields, 'KT1_sha', 'restored_sha',
              'h4c_B', 'h4c_sha'])
for name in panel.fit:
    seed, data = panel.generate(name)
    report, payload = check_output([sys.argv[1]], input=data).split(b'\n', 1)
    values = report.decode('ascii').split(',')
    n, used, z = len(data), int(values[-2]), int(values[-1])
    require(len(values) == len(fields) and int(values[0]) == n)
    require((used+7)//8 == z and used >= 32)
    wire, restored, other = payload[:z], payload[z:z+n], payload[z+n:]
    require(data == restored and digest(data) == digest(restored))
    require(not other or len(other) < n)
    require(not (wire[-1] & (2**(8*z-used)-1)))
    require(sum(map(int, values[-11:-7])) == sum(map(int, values[-7:-3])))
    out.writerow([name, seed, digest(data), *values, digest(wire), digest(restored),
                  len(other) if other else 'decline', digest(other) if other else ''])
