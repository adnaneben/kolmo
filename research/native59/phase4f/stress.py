#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Post-freeze diagnostic. No changes to the transfer panel or selector."""
import csv
import sys
from replay import M, background, library, measure, noise


def cases():
    a = noise('long-copy', M)
    yield 'twins', a + a
    yield 'rotated', a + a[17:] + a[:17]
    b = noise('uneven', M+1543)
    yield 'trailer', b + b + noise('trailing-noise', 19017)


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('requires Python assertions')
    background()
    lib = library()
    for i, (name, data) in enumerate(cases()):
        row = measure(lib, 'stress', 'long-copy', name, data)
        if i == 0:
            writer = csv.DictWriter(sys.stdout, fieldnames=list(row), lineterminator='\n')
            writer.writeheader()
        writer.writerow(row)
        sys.stdout.flush()
