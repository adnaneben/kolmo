#!/usr/bin/env python3
"""Check the exclusive queue before each command, stop long runs if it starts."""
import os
from pathlib import Path
import subprocess
import sys

def idle():
    path = os.environ.get('KOLMO_QUIET_LOG')
    logs = [Path(path)] if path else list(Path.home().glob('Kolmo-Reviews/review-*/evidence/quiet-window.log'))
    if not logs:
        sys.exit('No quiet-window log, set KOLMO_QUIET_LOG for this Mac.')
    for log in logs:
        active = set()
        for line in log.read_text().splitlines():
            parts = line.split()
            if len(parts) > 2:
                if parts[1] == 'start':
                    active.add(parts[2])
                elif parts[1] == 'end':
                    active.discard(parts[2])
        if active:
            print(f'{log} active: {active}', file=sys.stderr)
            return False
    return True

if __name__ == '__main__':
    if not idle():
        sys.exit(75)
    with subprocess.Popen(sys.argv[1:]) as job:
        try:
            while True:
                try:
                    sys.exit(job.wait(timeout=0.5))
                except subprocess.TimeoutExpired:
                    if not idle():
                        sys.exit(75)
        finally:
            if job.poll() is None:
                job.terminate()
