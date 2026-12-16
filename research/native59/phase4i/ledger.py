"""Attempt ledger for the resumable 4I runners screen.py and fixed.py.

Added 2026-12-16 for finding E-m5. Each cell is recorded as attempted, with a
UTC start time and the last quiet-window line the guard admitted on, before
its native call; its result goes to the .partial file and a done record with
the end time follows. On restart a cell with a result is skipped. A cell that
was attempted but has no result is marked blocked and is never re-run, so a
crashed or killed attempt cannot be silently replaced by a second one. An
item with a blocked cell is not finalized. The committed 4I evidence was
produced before this ledger existed.
"""
# SPDX-License-Identifier: Apache-2.0
from datetime import datetime, timezone
import json
import os

if not __debug__:
    raise SystemExit('research/native59/phase4i/ledger.py: refusing python -O')


def now():
    return datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%S.%fZ')


def durable(stream, text):
    stream.write(text)
    stream.flush()
    os.fsync(stream.fileno())


class Ledger:
    def __init__(self, path, results):
        """`results` holds the ids that already have a result in the .partial file."""
        self.path = path
        results = set(results)
        events = {'attempt': set(), 'blocked': set(), 'done': set(), 'adopted': set()}
        existed = path.exists()
        if existed:
            for line in path.read_text().splitlines():
                record = json.loads(line)
                if record.get('event') not in events or 'id' not in record:
                    raise SystemExit(f'{path}: unreadable ledger record {line[:80]!r}')
                events[record['event']].add(record['id'])
        attempted, blocked = events['attempt'], events['blocked']
        if not events['done'] <= attempted:
            raise SystemExit(f'{path}: a done record has no attempt')
        if existed and not results <= attempted | events['adopted']:
            raise SystemExit(f'{path}: a result has no attempt record; preserve the scratch and stop')
        if blocked & results:
            raise SystemExit(f'{path}: a blocked cell later gained a result; preserve the scratch and stop')
        self.blocked = set(blocked)
        self.stream = path.open('a')
        if not existed:
            for cell in sorted(results):
                self.record(cell, 'adopted', reason='result predates the attempt ledger')
        for cell in sorted(attempted - results - blocked):
            self.record(cell, 'blocked', reason='attempted without a result; not re-run')
            self.blocked.add(cell)

    def record(self, cell, event, **extra):
        durable(self.stream, json.dumps(dict(id=cell, event=event, **extra), sort_keys=True) + '\n')

    def begin(self, cell):
        self.record(cell, 'attempt', t0=now(), quiet=os.environ.get('P4_DEVGUARD_LAST'))

    def done(self, cell):
        self.record(cell, 'done', t1=now())

    def close(self):
        self.stream.close()
