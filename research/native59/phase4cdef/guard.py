"""Run an untimed task only while the Mac queue is clear."""
from pathlib import Path
import os, signal, subprocess, sys

def check():
    if sys.platform != 'darwin' or os.environ.get('GITHUB_ACTIONS') == 'true':
        return
    paths = list((Path.home()/'Kolmo-Reviews').glob('review-*/evidence/quiet-window.log'))
    if not paths:
        raise RuntimeError("Missing Mac timing log")
    for p in paths:
        active = set()
        lines = p.read_text().splitlines()
        for line in lines:
            fields = line.split()
            if len(fields) >= 3:
                if fields[1] == "start":
                    active.add(fields[2])
                if fields[1] == "end":
                    active.discard(fields[2])
        if active or not lines or ' end ' not in lines[-1]:
            raise RuntimeError("Mac timing might be active, stopping")

if __name__ == "__main__":
    check()
    with subprocess.Popen(sys.argv[1:], start_new_session=True) as task:
        try:
            while True:
                try:
                    sys.exit(task.wait(timeout=0.35))
                except subprocess.TimeoutExpired:
                    check()
        finally:
            if task.poll() is None:
                os.killpg(task.pid, signal.SIGTERM)
