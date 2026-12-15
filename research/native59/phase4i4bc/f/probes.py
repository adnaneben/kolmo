"""Synthetic arithmetic range and copy boundaries for the F lane only."""
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import json

ROOT = Path(__file__).resolve().parent
PLAN = json.loads((ROOT / "plan.json").read_text())

def probes():
    for n in PLAN["n"]:
        def offset(i):
            if n == 1025:
                return ((i * i + 251 * i) // 23) % 31
            if n == 4093:
                return 198 * (i % 53 == 1) + (i // 509)
            return 0
        yield bytes((41 + 197*i + offset(i)) % 256 for i in range(n))

if __name__ == "__main__":
    import sys
    with (Path(sys.argv[1]) / "raw").open("xb") as f:
        for block in probes():
            f.write(block)
