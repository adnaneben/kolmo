"""Repeated invocations run one frozen configuration at a time under the shared guard."""
import csv
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import zlib

from cases import AMPLE, CASES, FLOOR, LOG, MIB, PAD, jobs, page

base = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(base / 'phase4h/a'))
from control import layout, check, digest  # noqa: E402

env = {k: v for k, v in os.environ.items() if not k.startswith('KOLMO_')}
ARMS = ('ultra', 'stock', 'first', 'proved', 'reuse', 'admit')


def invoke(*args):
    blob = subprocess.check_output(list(map(str, args)), env=env)
    return {k: int(v) for k, v in (line.split() for line in blob.decode().splitlines())}


def attachments(f):
    info = subprocess.check_output(['pdfinfo', f], env=env)
    check(re.search(rb'(?m)^Pages:\s+1\s*$', info), 'page count')
    for filename, content in [('gauge.log', LOG), ('pad.bin', PAD)]:
        dest = f.with_name(filename)
        subprocess.run(['pdfdetach', '-savefile', filename, '-o', dest, f], check=True, env=env)
        check(dest.read_bytes() == content, (filename, 'payload'))


def config(folder, name, label):
    if label == 'ample':
        return AMPLE, 1, False
    measured = json.loads((folder / 'ample/rows.json').read_text())['proved']['pdx']
    return next((cap, t, fault) for key, cap, t, fault in jobs(name, len(page(name)), measured)
                if key == label)


def row(work, src, target, n, cap, t, fault, arm):
    stock = arm in ARMS[:2]
    mode = (ARMS if stock else ARMS[2:]).index(arm)
    info = invoke(work / ('stock' if stock else 'special'), src, target, 'encode', cap, t,
                  mode, int(fault))
    frame = target.read_bytes()
    info.update(invoke(work / 'stock', src, target, 'read', cap, t, 0, 0))
    parsed = layout(frame, n)
    pdf = parsed['route'] == 'VIDEO/PDF/t15'
    inner = ''
    if pdf:
        block, = parsed['blocks']
        check(block['plan'][0] == 12 and block['coded_offset'] == 52, 'PDF plan')
        child = frame[52:]
        size, = struct.unpack_from('<Q', child, 12)
        inner = layout(child, size)['route']
        if not stock:
            check(size == info['pdx'], 'wrong nested length')
            check(info['declared'] <= cap and info['pdx'] <= info['budget'], 'admission')
    if not stock:
        check(info['scans'] == 1, 'unexpected forward pass count')
        check(info['budget'] == max(0, cap - n - FLOOR - 2 * MIB), 'budget')
        if info['swaps']:
            check(info['proposed'] == info['pdx'] >= info['minimum'], 'recipe cost')
        info['selected'] = info['stored'] if pdf else 0
    return dict(arm=arm, frame_bytes=len(frame), route=parsed['route'], nested=inner,
                frame_sha256=digest(frame), **info)


def run(work, name, label, step=None):
    check(name in CASES, name)
    folder = work / name
    cap, t, fault = config(folder, name, label)
    target = folder / label
    groups = ['proved','reuse','admit']
    if not fault:
        groups.insert(0,'controls')
    if step is None or step == groups[0]:
        target.mkdir(parents=True)
    src = folder / 'page.pdf'
    data = page(name)
    if label == 'ample' and step in (None, 'controls'):
        src.write_bytes(data)
        if name != 'adler':
            attachments(src)
    check(src.read_bytes() == data, 'different generator')
    partial = target / 'partial.json'
    rows = json.loads(partial.read_text()) if partial.exists() else {}
    expected = ARMS[3 if fault else 0:]
    for arm in expected:
        if step and step != ('controls' if arm in ARMS[:3] else arm):
            continue
        check(arm not in rows, 'duplicate arm')
        frame = target / arm
        r = row(work, src, frame, len(data), cap, t, fault, arm)
        rows[arm] = dict(case=name, config=label, n=len(data), cap=cap, t=t, **r)
        print(name, label, arm, r['frame_bytes'], r['route'], r.get('stored'),
              r.get('requests'), r.get('pre_search'), r.get('post_proof'), flush=True)
    if step and step != groups[-1]:
        partial.write_text(json.dumps(rows) + '\n')
        return
    check(list(rows) == list(expected), 'incomplete arms')
    (target / 'rows.json').write_text(json.dumps(rows) + '\n')
    audit(folder, label, rows)


def audit(folder, label, rows):
    case = folder / label
    fault = label == 'fault'
    control = folder / 'ample' if fault else case
    if not fault:
        check((case / 'first').read_bytes() == (case / 'stock').read_bytes(), 'first fit')
    first = json.loads((control / 'rows.json').read_text())['first']
    proved = rows['proved']
    reuse = rows['reuse']
    admit = rows['admit']
    for arm, r in rows.items():
        if arm in ARMS[3:]:
            check(r['stored'] >= first['stored'] and r['rebuilt'] >= first['rebuilt'], 'coverage')
            check(r['selected'] == proved['selected'], 'final coverage')
            check((case / arm).read_bytes() == (case / 'proved').read_bytes(), 'frame drift')
            check(r['refused'] == int(fault), 'fault not exercised')
            if fault:
                check(r['stored'] == first['stored'] and not r['swaps'], 'failed allocation')
                check((case / arm).read_bytes() == (control / 'stock').read_bytes(), 'fault result')
        if label == 'workers':
            check((case / arm).read_bytes() == (folder / 'ample' / arm).read_bytes(), 'workers')
    check(all(reuse[k] == v for k, v in proved.items() if k not in ('arm','extra_census')),
          'census reuse changed a decision')
    check(not reuse['extra_census'] and not admit['extra_census'], 'extra census')
    if admit['stored'] != proved['stored']:
        check(proved['pdx'] > proved['budget'] and admit['stored'] == first['stored']
              and not proved['selected'], 'unjustified swap veto')


def emit(path, records):
    keys = list(dict.fromkeys(k for r in records for k in r))
    with path.open('w', newline='') as output:
        writer = csv.DictWriter(output, fieldnames=keys, lineterminator='\n')
        writer.writeheader()
        writer.writerows(records)


def collect(work):
    inputs = []
    records = []
    for name in CASES:
        folder = work / name
        data = page(name)
        check(data == (folder / 'page.pdf').read_bytes(), 'input')
        inputs.append(dict(case=name, n=len(data), sha256=digest(data),
                           attachments='corrupted' if name == 'adler' else '2/2',
                           zlib=zlib.ZLIB_RUNTIME_VERSION))
        pdx = json.loads((folder / 'ample/rows.json').read_text())['proved']['pdx']
        for label, cap, t, fault in jobs(name, len(data), pdx):
            path = folder / label
            rows = json.loads((path / 'rows.json').read_text())
            check(list(rows) == list(ARMS[3 if fault else 0:]), 'incomplete configuration')
            audit(folder, label, rows)
            for arm, r in rows.items():
                check((r['case'],r['config'],r['cap'],r['t']) == (name,label,cap,t), 'job')
                check(digest((path / arm).read_bytes()) == r['frame_sha256'], 'frame hash')
                records.append(r)
    check(len(records) == 99, 'arm count')
    emit(work / 'inputs.csv', inputs)
    emit(work / 'frames.csv', records)


if __name__ == '__main__':
    scratch = Path(sys.argv[1])
    if sys.argv[2:] == ['collect']:
        collect(scratch)
    else:
        run(scratch, *sys.argv[2:])
