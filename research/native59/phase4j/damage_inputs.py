# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-23 (lane SF): new file, test only, not codec code. The damage input that build.sh damage adds to
# $DAMAGE_FILES: 2,600,000 bytes (about the size of the dev corpus's img8__hubble, which lanes/S-verify-equiv.md used),
# so that its column is above the one-thread multi-start walk's MW_MIN = 2 MiB (inverse.c mask_walk()) and the
# normal build's one-thread decodes take that walk at full scale (lane S's three damage files are all below 2 MiB:
# there only the test-scale twin reached the walk). Seeded, so the file is the same on every machine: word text
# with numbers, then 16-bit little-endian samples of a slow wave with noise (a column of mixed statistics).
#   python3 -I damage_inputs.py OUT
import random, sys
r = random.Random(20261223)
words = ("the of and a to in is you that it he was for on are as with his they at be this have from or one had by "
         "word but not what all were we when your can said there use an each which she do how their if will up other "
         "about out many then them these so some her would make like him into time has look two more write go see").split()
n, text = 2600000, bytearray()
while len(text) < 1600000:
    text += r.choice(words).encode() + (b"\n" if r.random() < 0.05 else b" ")
    if r.random() < 0.02:
        text += str(r.randrange(100000)).encode() + b" "
d = bytearray(text[:1600000])
v = 0
while len(d) < n:
    v = (v + r.randrange(-300, 301)) % 65536
    d += bytes((v & 255, v >> 8))
open(sys.argv[1], "wb").write(bytes(d[:n]))
