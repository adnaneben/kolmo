#!/usr/bin/env python3
"""Gate one build/test on the exclusive Mac queue and stop if it opens.

Since 2026-12-16 this delegates to the shared slot-and-log guard
(../devguard/devguard.py, finding B155-1). The earlier version used set
semantics for open lines, sent SIGTERM only and took no slot. Evidence and
candidate-manifest.csv in this directory predate the change.
"""
import os
from pathlib import Path
import sys

guard = Path(__file__).resolve().parent.parent / 'devguard' / 'devguard.py'
os.execv(sys.executable, [sys.executable, '-B', str(guard), 'nice', '-n', '19', *sys.argv[1:]])
