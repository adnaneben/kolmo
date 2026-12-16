"""Independent 4I development controls for file, pipe, range and archive paths."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess as sp
import sys
import tempfile
import threading

HERE = Path(__file__).resolve().parent
H = HERE.parents[1]/'phase4h'
sys.path.insert(0, str(H/'path'))
from paths import (PINS, ENV, FLAGS, CC, prepare, call, command, check, digest, GIB,
                   MIB, layout, inspect_stream)

PLAN = json.loads((HERE/'io-plan.json').read_text())
SEED = PLAN['seed'].encode()


def uniform(tag, count):
    return hashlib.shake_256(SEED+tag).digest(count)


def large():
    # Each band has unique content. The last 257 bytes cross the 64 MiB cut.
    data = bytearray()
    for j in range(64):
        if j%4 == 0:
            piece = b''.join(b'job=%02d node=%03d stencil=%d\n'%(j, i, i%23)
                             for i in range(500))
        elif j%4 == 1:
            piece = b''.join(struct.pack('<IHH', j*4096+i, i//5, (i*j)%1000)
                             for i in range(4096))
        elif j%4 == 2:
            piece = bytes(((i//96)^i^j)&255 for i in range(256*96))
        else:
            piece = uniform(bytes([j]), 32768)
        data.extend((piece*(MIB//len(piece)+1))[:MIB])
    return bytes(data) + uniform(b'last',257)


def pipe():
    ledger = b''.join(b'R%05d %03d\n'%(i,i%127) for i in range(1600))
    return ((ledger*61)[:MIB] + uniform(b'index',32768)*32 + uniform(b'pipe',23))


def directory():
    # Names and metadata are input to archive serialization only.
    payloads = []
    for i in range(16):
        if i%4 == 0:
            data = (b'<leaf v="%d"/>\n'%i)*(13+i)
        elif i%4 == 1:
            data = uniform(bytes([0,i]), 410+i*71)
        elif i%4 == 2:
            data = b''.join(struct.pack('<HH',i,v//9) for v in range(97+i))
        else:
            data = payloads[-2]
        payloads.append(data)
    return [(f'grp{i//4}/item{i:02}.'+('bin','xml','txt','dat')[i%4], data)
            for i,data in enumerate(payloads)]
