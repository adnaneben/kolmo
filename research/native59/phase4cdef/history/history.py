# SPDX-License-Identifier: Apache-2.0
"""Verify the frozen Mac packages and replay their adaptive T1 sizes."""
import csv
import hashlib
import io
import posixpath
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(HERE.parent))
from guard import check

P3 = '3e56814c8681199d614523a870a0e0cb554021a9'
P4 = '9f2bca02723b50b04d2e8750d64ba5d20156d8a4'
HANDOFF = 'de576c846fa8867fd700f58075db2b7b4967aedd'
MAIN = '8e2d15029a09eebb9060f473a774c944774304c8'
PANEL = HERE.parents[1] / 'phase4b/evidence/final.csv'
PACKAGES = (
    ('native59-phase3-window1', P3, 'phase3', 'p3', b'N3',
     'e9af46ea8e593339dea200f7bd1dfb6b1023031d3968f9a70ac87590a419c1dc'),
    ('native59-phase4-guarded', P4, 'phase4', 'n4', b'N4',
     '68128e4c873ab08a30b48c9d6b01fcd7f8d0db971a91037742c06c602d6f6e57'),
)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def git(*args):
    check()
    return subprocess.check_output(['git', *args], cwd=ROOT)


def verify_package(path, commit, phase, expected):
    manifest = (path / 'SHA256SUMS').read_bytes()
    require(sha(manifest) == expected, 'wrong frozen manifest')
    for line in manifest.decode().splitlines():
        digest, name = line.split('  ', 1)
        require(sha((path / name).read_bytes()) == digest, f'{phase} changed {name}')
    require((path / 'build.txt').read_text().splitlines()[0] == commit, 'wrong build')
    if phase == 'phase4':
        for arm in ('native', 'native-aa'):
            require((path / f'p4-{arm}.commit').read_text().strip() == commit, 'wrong sidecar')

    # Hash source entries against the recorded commit, never the live tree.
    tree = git('archive', '--format=tar', commit, 'src/algo', 'research/native59')
    with tarfile.open(fileobj=io.BytesIO(tree), mode='r:') as archive:
        for line in (path / 'source.sha256').read_text().splitlines():
            digest, source = line.split('  ', 1)
            name = posixpath.normpath('research/native59/' + phase + '/' + source)
            with archive.extractfile(name) as f:
                require(sha(f.read()) == digest, f'{phase} changed source {name}')


def inputs(directory):
    require(sha(PANEL.read_bytes()) ==
            'e5097760ab948ea09679aa014e9441fa920fefb43dcd396274da8f5a0cb9a148',
            'changed Phase 4B panel')
    with PANEL.open(newline='') as stream:
        rows = list(csv.DictReader(stream))
    require(len(rows) == 18, 'panel length')
    files = []
    for i, row in enumerate(rows):
        check()
        raw = directory / f'{i}.bin'
        data = raw.read_bytes()
        h = 1469598103934665603  # tests/independence/inputs.c
        for byte in data:
            h = ((h ^ byte) * 1099511628211) & 0xffffffffffffffff
        require(len(data) == int(row['n']) and f'{h:016x}' == row['fnv'], f'input {i}')
        if row['panel'] == 'archive':
            require(data == git('archive', '--format=tar', MAIN, 'src'), 'source tar')
        elif row['panel'] == 'repository':
            require(data == (ROOT / row['name']).read_bytes(), row['name'])
        files.append((raw, [i, row['panel'], row['name'], len(data), row['fnv'], sha(data)]))
    return files


def replay(path, prefix, raw, suffix, magic, n):
    frame = Path(str(prefix) + '.adaptive.' + suffix)
    for action, stage in (('prep', 'adaptive_enc'), ('check', 'adaptive_dec')):
        check()
        result = subprocess.run([path / 'cell.sh', 'native', action, stage, prefix, '1', raw],
                                capture_output=True, check=True)
        require(not result.stdout and not result.stderr, f'unexpected {action} output')
        data = frame.read_bytes()
        require(24 <= len(data) <= n + 24 and data[:2] == magic and
                int.from_bytes(data[4:8], 'little') == n, 'wrong frame')
        if action == 'prep':
            prepared = data
        else:
            require(prepared == data, 'check modified the prepared frame')
    return [len(prepared), sha(prepared)]


def main(directory):
    check()
    git('merge-base', '--is-ancestor', P3, P4)
    git('merge-base', '--is-ancestor', P4, HANDOFF)
    require(git('rev-list', '--count', P4 + '..' + HANDOFF).strip() == b'5', 'handoff ancestry')
    for name, commit, phase, _, _, expected in PACKAGES:
        verify_package(ROOT.parent / name, commit, phase, expected)
    files = inputs(directory)
    with tempfile.TemporaryDirectory(prefix='kolmo-history-') as tmp:
        for raw, row in files:
            for name, _, _, suffix, magic, _ in PACKAGES:
                prefix = Path(tmp) / f'{row[0]}-{suffix}'
                row.extend(replay(ROOT.parent / name, prefix, raw, suffix, magic, row[3]))
            require(sha(raw.read_bytes()) == row[5], 'raw bytes changed')
            row.append(1)
    writer = csv.writer(sys.stdout, lineterminator='\n')
    writer.writerow(['id', 'panel', 'name', 'n', 'fnv', 'raw_sha256',
                     'p3_frame', 'p3_sha256', 'p4_frame', 'p4_sha256', 'verified'])
    writer.writerows(row for _, row in files)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('usage: history.py DIRECTORY_OF_NUMBERED_INPUTS')
    main(Path(sys.argv[1]).resolve())
