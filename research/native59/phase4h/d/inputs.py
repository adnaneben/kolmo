# SPDX-License-Identifier: Apache-2.0
"""Generated 4H-D exposure. All streams are independent of previous panels."""
from io import BytesIO
from tarfile import TarInfo, USTAR_FORMAT, open as taropen
from random import Random

SEED = 0x4d0e


def generate():
    r = Random(SEED)
    def draws(n, low, high):
        return bytes(r.randrange(low, high) for _ in range(n))

    vocab = [bytes(r.randrange(97, 123) for _ in range(r.randrange(3, 13)))
             for _ in range(192)]
    def record(i):
        return (b'%05d/%02d UTC ' % (i, r.randrange(32)) +
                b' '.join(r.choice(vocab) for _ in range(7)) +
                b' value=%04x\n' % r.randrange(65536))
    text = b''.join(record(i) for i in range(600))[:32768]
    yield 'record', text
    data = BytesIO()
    with taropen(mode='w', fileobj=data, format=USTAR_FORMAT) as tar:
        for i in range(16):
            item = TarInfo('d/reports/part-%03d' % i)
            body = record(i) * 3 if i % 3 else r.randbytes(843)
            item.size = len(body)
            tar.addfile(item, BytesIO(body))
    yield 'tar', data.getvalue()
    first = r.randbytes(15971)
    yield 'copy', first + first + r.randbytes(721)
    yield 'padding', b''.join(record(i).ljust(256, b'\0') for i in range(128))
    yield 'drift', b''.join(draws(512, 3*i, 3*i+56) for i in range(64))
    yield 'width', b''.join(record(i)[:1+((i//37)%6)*12] for i in range(700))
    yield 'abrupt', text[:16384] + draws(16384, 152, 256)
    yield 'noise', r.randbytes(32768)
