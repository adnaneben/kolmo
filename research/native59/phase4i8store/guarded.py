"""Serialize with earlier untimed development on the shared host."""
# SPDX-License-Identifier: Apache-2.0
import ctypes
import fcntl
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
GUARD = ROOT / "research/native59/phase4cdef/guard.py"
SLOT = Path("/private/tmp/kolmo4i-7729329661/dev.slot")

with SLOT.open("rb") as slot:
    try:
        fcntl.flock(slot, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        raise SystemExit("Shared development slot is occupied")
    if sys.platform == "darwin":
        status = ctypes.CDLL(None).pthread_set_qos_class_self_np(9, 0)
        print(f"Background thread QoS return code {status}", flush=True)
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
    raise SystemExit(subprocess.call([sys.executable, "-B", str(GUARD), *sys.argv[1:]], cwd=ROOT, env=env))
