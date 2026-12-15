"""Generate only synthetic Flate wrappers. Check each frame and boundary."""
import ctypes
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import sys
import zlib

from page import one_page

if sys.platform == 'darwin':
    lib = ctypes.CDLL(None)
    assert lib.pthread_set_qos_class_self_np(9, 0) == 0 and lib.qos_class_self() == 9
if not __debug__:
    raise RuntimeError("Assertions required")
fixture = Path('tests/pdfflate/zlib_strategies.pdf').read_bytes()
os.chdir(sys.argv[1])
report = []


def digest(data):
    return sha256(data).hexdigest()


def pdf(*parts):
    def piece(i, stream):
        return (b'%d 0 obj\n<< /Length %d /Filter /FlateDecode >>\nstream\n' %
                (i, len(stream))) + stream + b'\nendstream\nendobj\n'
    return b'%PDF-1.7\n' + b''.join(piece(i, x) for i, x in enumerate(parts, 1)) + b'%%EOF\n'


def execute(exe, name, mode):
    out = subprocess.check_output(['./' + exe, name, str(mode)], text=True)
    print(out, flush=True, end='')
    report.extend(out.splitlines())
    return [row.split() for row in out.splitlines()]


b = b''.join(b'BT /F1 12 Tf %04d %04d Td (Invoice item %07d) Tj ET\n' %
             (i * 3 % 977, i * 7 % 349, i) for i in range(12500))
B = zlib.compress(b, 6)
A = zlib.compress(bytes(1400000), 6)
for _ in range(6):
    size = len(pdf(A, B))
    a = bytes(7 * size + 2**20 - (len(b) - len(B)) // 2 + len(A))
    A = zlib.compress(a, 6)
cases = {'A': pdf(A), 'B': pdf(B), 'AB': pdf(A, B), 'BA': pdf(B, A)}
n = len(cases['AB'])
both = n + len(a) - len(A) + len(b) - len(B)
budget = 8 * n + 2**20
assert n >= 65536 and len(A) >= 1024 and len(B) * 8 >= n > len(A) * 8
assert both > budget >= max(n + len(a) - len(A), n + len(b) - len(B))
report += ['zlib ' + zlib.ZLIB_RUNTIME_VERSION,
           'A inflated %d deflated %d' % (len(a), len(A)),
           'B inflated %d deflated %d' % (len(b), len(B)),
           'layout case policy input ceiling streams matched rebuilt deflated inflated body pdx1 retries']
for name, data in cases.items():
    Path(name).write_bytes(data)
    report.append('input-sha256 %s %s' % (name, digest(data)))
    for cap in ([budget] if len(name) == 1 else [0, both - 1, both, both + 1]):
        rows = execute('probe', name, cap)
        for i, r in enumerate(rows):
            want = name if len(name) == 1 or cap >= both else ('B' if i else name[0])
            assert int(r[5]) == len(name) and int(r[7]) == len(want)
            assert int(r[8]) == sum(len(x) for tag, x in [('A', A), ('B', B)] if tag in want)
            assert int(r[9]) == sum(len(x) for tag, x in [('A', a), ('B', b)] if tag in want)
            assert int(r[-1]) == int(i and name == 'AB' and cap < both)

# Negative control. Both expanded streams exceed half the available expansion.
C = zlib.compress(b + b, 6)
ac = pdf(A, C)
Path('AC').write_bytes(ac)
report += ['C inflated %d deflated %d' % (len(b) * 2, len(C)),
           'input-sha256 AC ' + digest(ac)]
room = len(ac) * 7 + 2**20
assert len(a) - len(A) <= room < len(a) - len(A) + 2 * len(b) - len(C)
assert min(len(a), 2 * len(b)) > room // 2
first, reserve = execute('probe', 'AC', 0)
assert int(first[8]) == len(A) and int(reserve[8]) == 0 and reserve[-1] == '1'
# Two direct controls. A mixed dictionary must disqualify the retry.
mixed = cases['AB'][:-6] + b'3 0 obj\n<< /Length 1100 /Filter /DCTDecode >>\nstream\n' + bytes(1100) + b'\nendstream\nendobj\n%%EOF\n'
for key, data in [('mixed', mixed), ('zlib_strategies.pdf', fixture)]:
    Path(key).write_bytes(data)
    report.append('input-sha256 %s %s' % (key, digest(data)))
    first, reserve = execute('probe', key, 0)
    assert first[3:] == reserve[3:] and reserve[-1] == '0'
# Independently parse one real PDF file, then check both embedded files.
doc = one_page(A, B)
Path('page.pdf').write_bytes(doc)
info = subprocess.check_output(['pdfinfo', 'page.pdf'], text=True, env=dict(os.environ, LC_ALL='C'))
assert next(row.split()[1] for row in info.splitlines() if row.startswith('Pages:')) == '1'
for i, payload in enumerate((a, b), 1):
    path = Path('attachment-%d' % i)
    subprocess.run(['pdfdetach', '-save', str(i), '-o', str(path), 'page.pdf'], check=True)
    assert path.read_bytes() == payload
    report.append('attachment-sha256 %d %s' % (i, digest(payload)))
report += ['input-sha256 page.pdf ' + digest(doc), 'pdfinfo pages 1 pdfdetach exact 2']
first, reserve = execute('probe', 'page.pdf', 0)
assert int(first[8]) == len(A) and int(reserve[8]) == len(B) and reserve[-1] == '1'
report.append('frame case policy input bytes route retries')
for name in ('page.pdf', 'AB', 'BA', 'AC'):
    frames = execute('stock', name, 'frames') + execute('probe', name, 'frames')
    encoded = {r[2]: Path(name + '.' + r[2] + '.klm').read_bytes() for r in frames}
    assert encoded['stock'] == encoded['first']
    assert int(frames[-1][-1]) == int(name in ('AB', 'AC', 'page.pdf'))
    execute('stock', name, 'verify')
    for k, buf in encoded.items():
        assert len(buf) <= len(encoded['plain'])
        report.append('frame-sha256 %s %s %s' % (name, k, digest(buf)))
Path('results.txt').write_text('\n'.join(report) + '\n')
