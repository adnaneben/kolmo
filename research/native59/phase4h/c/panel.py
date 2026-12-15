"""Exposed generated development traces, untimed and deterministic."""
import csv
import hashlib
import struct
import subprocess
import sys
from collections import Counter
from math import log2

from controls import from_frozen, lift, model, price, read, write
from ref import decode, require


def sha(data):
    return hashlib.sha256(data).hexdigest()


def panel():
    n = 8192
    seed = b'kolmo-phase-4h-C-v1'
    noise = hashlib.shake_256(seed).digest(n)
    yield 'tiny', b'K'
    yield 'zeros', bytes(65538)
    yield 'sparse', bytes((x % 3 if x < 26 else 0) for x in noise)
    yield 'skew', bytes(x if x < 5 else y % 2 for x, y in zip(noise, noise[::-1]))
    yield 'json', b''.join(
        b'{"time":%d,"disk":"%c","pending":%d,"active":%d}\n' %
        (i, 65+x%11, y, x%2) for i, (x, y) in enumerate(zip(noise, noise[3:]), 1)
    )[:n]
    yield 'copy', noise[:3959] + b'/' + noise[:3959] + noise[7919:]
    yield 'drift', noise[:2048]+bytes(2048)+noise[2048:4096]+b'abba'*512
    yield 'noise', noise


def unpack(data):
    while data:
        z = int.from_bytes(data[:4], 'little')
        require(0 < z <= len(data)-4)
        yield data[4:4+z]
        data = data[4+z:]


def check_rows(trial):
    for name, raw in panel():
        n = len(raw)
        h0 = round(sum(a*log2(n/a) for a in Counter(raw).values()), 3)
        payload = subprocess.check_output([trial], input=raw)
        tape, pool_header, single_header, *wires = unpack(payload)
        events = list(struct.iter_unpack('<BH', tape))
        require(lift(events) == raw and len(wires) == 6)
        fixed = wires[0][:model(wires[0])[1]]
        base = dict(family=name, n=n, sha_in=sha(raw), h0_bits=h0)
        raw_frame = b'H4R1' + struct.pack('<I', n) + raw

        def log(wire, seq, tag, out, terminal, padding=0):
            require(out == raw and sha(out) == sha(raw))
            z = len(wire)
            if tag == 'raw':
                stats, header, j = [0, 0, '', '', ''], 8, 8
                tape_id = ''
            else:
                rows, j = model(wire)
                header = 10
                stats = price(seq, rows, 1 << wire[4], tag == 'pool')
                tape_id = sha(b''.join(struct.pack('<BH', *x) for x in seq))
            states = wire[5] if tag == 'rans' else 0
            coded = 8*(z-j)-terminal-padding
            require(coded >= 0 and 8*z == 8*header+8*(j-header)+terminal+padding+coded)
            return dict(**base, configuration=tag, bits=0 if tag=='raw' else wire[4], lanes=states,
                        events=len(seq), literal=sum(t == 0 for t, a in seq),
                        tape_sha=tape_id, transitions=stats[0], bypass_bits=stats[1],
                        fitted_bits=stats[2], normalized_bits=stats[3], held_half_bits=stats[4],
                        fixed_B=header, tables_B=j-header, coded_bits=coded,
                        terminal_bits=terminal, pad_bits=padding, total_B=z,
                        trial_minus_raw_B=z-n, smaller_than_input=int(z<n),
                        min_with_raw_B=min(z,len(raw_frame)), sha_wire=sha(wire), sha_out=sha(out))

        require(raw_frame[:4] == b'H4R1' and int.from_bytes(raw_frame[4:8], 'little') == n)
        yield log(raw_frame, [], 'raw', raw_frame[8:], 0)
        require([(w[4], w[5]) for w in wires] ==
                [(12, 1), (12, 2), (12, 4), (12, 8), (10, 4), (14, 4)])
        for wire in wires:
            require(from_frozen(wire, events) == wire)
            if wire[4] == 12:
                require(wire[6:len(fixed)] == fixed[6:])
            out = decode(wire, n)
            for bad in (wire[:-1], wire+b'\0', b'\0'+wire[1:], wire[:5]+b'\x03'+wire[6:]):
                try:
                    decode(bad, n)
                except ValueError:
                    continue
                raise AssertionError("malformed stream accepted")
            yield log(wire, events, 'rans', out, 32*wire[5])
        single = []
        for tag, arg in events:
            if tag >= 5:
                single.extend([(5, 0)] * ((1 << (tag-5)) + arg))
            else:
                single.append((tag, arg))
        for tag, form, header, seq, arithmetic in (
                ('huffman', 0, fixed, events, False), ('range', 0, fixed, events, True),
                ('pool', 1, pool_header, events, True), ('single', 2, single_header, single, True)):
            wire, pad = write(seq, header, form, arithmetic)
            recovered, out = read(wire)
            require(recovered == seq)
            yield log(wire, seq, tag, out, 32 if arithmetic else 0, pad)


if __name__ == '__main__':
    lines = list(check_rows(sys.argv[1]))
    require(len(lines) == 88)
    writer = csv.DictWriter(sys.stdout, fieldnames=list(lines[0]), lineterminator='\n')
    writer.writeheader()
    writer.writerows(lines)
