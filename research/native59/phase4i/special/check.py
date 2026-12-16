"""Offline audit of committed evidence. No binaries or external inputs needed."""
import csv
from hashlib import sha256
from pathlib import Path
import re
import sys

from cases import CASES, FLOOR, MIB, jobs, page

ARMS = ('ultra', 'stock', 'first', 'proved', 'reuse', 'admit')


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def table(path):
    with path.open(newline='') as src:
        return list(csv.DictReader(src))


def main(folder):
    inputs = table(folder / 'inputs.csv')
    rows = table(folder / 'frames.csv')
    require(len(inputs) == len(CASES) and len(rows) == 99, 'incomplete panel')
    by_job = {(r['case'], r['config'], r['arm']): r for r in rows}
    require(len(rows) == len(by_job), 'repeated job')
    checked = 0
    for name, input_row in zip(CASES, inputs):
        data = page(name)
        require(name == input_row['case'] and len(data) == int(input_row['n']), name)
        require(sha256(data).hexdigest() == input_row['sha256'], 'generator or zlib')
        measured = int(by_job[name, 'ample', 'proved']['pdx'])
        for label, cap, t, fault in jobs(name, len(data), measured):
            checked += 1
            controls = 'ample' if fault else label
            first = by_job[name, controls, 'first']
            stock = by_job[name, controls, 'stock']
            require(stock['frame_sha256'] == first['frame_sha256'], 'stock parity')
            proved = by_job[name, label, 'proved']
            reuse = by_job[name, label, 'reuse']
            require(all(k in ('arm', 'extra_census') or v == reuse[k]
                        for k, v in proved.items()), 'census drift')
            for arm in ARMS[3 if fault else 0:]:
                r = by_job[name, label, arm]
                key = (name, label, arm)
                require([int(r[k]) for k in ('cap', 't', 'n')] == [cap, t, len(data)], key)
                require(1 < int(r['declared']) <= cap and int(r['frame_bytes']) >= 52, key)
                require(re.fullmatch('[a-f0-9]{64}', r['frame_sha256']), key)
                if t > 1:
                    require(r['frame_sha256'] == by_job[name, 'ample', arm]['frame_sha256'], key)
                if arm in ARMS[:2]:
                    continue
                require(int(r['budget']) == max(0, cap - len(data) - FLOOR - 2*MIB), key)
                require(int(r['scans']) == 1 and int(r['refused']) == int(fault), key)
                require(int(r['stored']) >= int(first['stored']), key)
                require(int(r['rebuilt']) >= int(first['rebuilt']), key)
                pdf = r['route'] == 'VIDEO/PDF/t15'
                require(int(r['selected']) == (int(r['stored']) if pdf else 0), key)
                if pdf:
                    require(r['nested'] and int(r['pdx']) <= int(r['budget']), key)
                if int(r['swaps']):
                    require(int(r['minimum']) <= int(r['pdx']) == int(r['proposed']), key)
                if arm in ('reuse','admit'):
                    require(not int(r['extra_census']), key)
                    for k in ('frame_sha256','frame_bytes','declared','selected','route','nested'):
                        require(r[k] == proved[k], (key,k))
                    if r['stored'] != proved['stored']:
                        require(r['stored'] == first['stored'] and not pdf and
                                int(proved['pdx']) > int(proved['budget']), key)
                if fault:
                    require(r['frame_sha256'] == stock['frame_sha256'] and not int(r['swaps']), key)
    require(checked == 17, 'job count')
    for field in ('extra_census','searches','trials','krf_calls','requests','request_bytes',
                  'pre_search','pre_diff','post_proof'):
        print(field, *(sum(int(r[field]) for r in rows if r['arm'] == arm)
                       for arm in ARMS[3:]))
    print('17 configurations, 99 frames, 6 generated inputs')


if __name__ == '__main__':
    main(Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent / 'evidence')
