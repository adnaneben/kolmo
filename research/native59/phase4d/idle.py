#!/usr/bin/env python3
"""Gate one build/test on the exclusive Mac queue and stop if it opens."""
import os
from pathlib import Path
import signal
import subprocess
import sys


def idle():
    logs = list(Path.home().glob('Kolmo-Reviews/review-*/evidence/quiet-window.log'))
    if sys.platform == 'darwin' and not logs:
        sys.exit('No Mac queue log available')
    for log in logs:
        active = set()
        for line in log.read_text().splitlines():
            parts = line.split()
            if len(parts) >= 3:
                if parts[1] == 'start':
                    active.add(parts[2])
                elif parts[1] == 'end':
                    active.discard(parts[2])
        if active:
            sys.exit(f'Active queue in {log}: {sorted(active)}')


idle()
with subprocess.Popen(['nice', '-n', '19', *sys.argv[1:]], start_new_session=True) as job:
    try:
        while True:
            try:
                sys.exit(job.wait(timeout=0.5))
            except subprocess.TimeoutExpired:
                idle()
    finally:
        if job.poll() is None:
            os.killpg(job.pid, signal.SIGTERM)
