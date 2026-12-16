"""Read-only projection of the recorded perfgraph development rows. No replay."""
# SPDX-License-Identifier: Apache-2.0
from collections import defaultdict
import csv
import hashlib
import json
from pathlib import Path
import sys

BASE = Path('benchmark/perfgraph/rows/dev.jsonl')


def aggregate(out):
    groups = defaultdict(dict)
    binaries = {}
    raw = BASE.read_bytes()
    for line in raw.splitlines():
        r = json.loads(line)
        if r['set']!='dev' or r['threads']!=1 or r['error'] or not all(r['rt_ok']):
            raise ValueError('historical coverage changed')
        binary = r['binary_sha256']
        key = (r['config'],binary,r['size_only'])
        inp = r['input_sha256']
        if inp in groups[key]:
            raise ValueError('duplicate')
        groups[key][inp] = r['input_bytes'],r['comp_bytes'],r['comp_sha']
        binaries[binary] = r['version'] or r['snapshot_label']
    print('historical dev rows',len(raw.splitlines()),'source_sha256',hashlib.sha256(raw).hexdigest())
    ordered = sorted((cfg,b) for cfg,b,only in groups if only)
    if len(ordered)*2!=len(groups):
        raise ValueError('unpaired')
    reference = groups[(*ordered[0],True)]
    with out.open('w',newline='') as f:
        w = csv.writer(f,lineterminator='\n')
        w.writerow(['config','binary_sha256','historical_label','inputs','raw_bytes','output_bytes',
                    'repeat_size_changes','repeat_digest_changes','version_record_valid'])
        for cfg,b in ordered:
            sample = groups[cfg,b,True]
            repeat = groups[cfg,b,False]
            if sample.keys()!=reference.keys() or sample.keys()!=repeat.keys():
                raise ValueError('unmatched')
            w.writerow([cfg,b,binaries[b],len(sample),sum(v[0] for v in sample.values()),
                        sum(v[1][0] for v in sample.values()),
                        sum(len(set(v[1]+repeat[k][1]))>1 for k,v in sample.items()),
                        sum(len(set(v[2]+repeat[k][2]))>1 for k,v in sample.items()),
                        'unknown' if cfg.startswith('kolmo') else int('Error:' not in binaries[b])])


if __name__=='__main__':
    aggregate(Path(sys.argv[1]))
