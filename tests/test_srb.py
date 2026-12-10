#!/usr/bin/env python3
"""Stream-rebuild route (codec 58, FORMAT.md 7.6) through the command line.

The route is behind the `e` switch (KOLMO_T_REBUILD: -9e, -Ue, --rebuild; here KOLMO_REBUILD=1, the same bit):
without it -9 and -U never write codec 58. Inputs are made here: bzip2 streams from Python's bz2 (levels 1 and 9,
several streams, inside a tar), a GIF and a TIFF whose LZW is written by a plain greedy encoder (GIF form, and TIFF form with early
change). With the switch, every input must round-trip at -5, -9 and -U; at -9 and -U the frame must be a rebuild frame
(`kolmo -l` names the engine `rebuild`) smaller than at -5; -U is never larger than -9; output must not depend on the
thread count; levels 1-7 never write codec 58; damaged rebuild frames fail with an error, never a crash; under -U -M
256M and 300M the route has no room and the file gets the normal frame; peak memory stays under -M; a frame decodes
under -M at its declared figure and fails cleanly one MiB below. Two inputs must not be routed: a TIFF with PackBits
strips (not looked for by default) and a bzip2 stream of random bytes (left as it is by the first-block probe).
usage: test_srb.py build/kolmo"""
import bz2, io, os, random, struct, subprocess, sys, tarfile, tempfile

K = sys.argv[1]
tmp = tempfile.mkdtemp(prefix='srb')
rng = random.Random(58)


def text(n):
    """log lines: block sorting codes them well, Kolmo's own coders better"""
    lv = ('INFO', 'INFO', 'INFO', 'WARN', 'DEBUG', 'ERROR'); mods = ('net', 'db', 'cache', 'auth', 'http', 'sched')
    out = []; t = 1700000000; size = 0
    while size < n:
        t += rng.randint(0, 3)
        line = '%d %s %s[%d]: request %d took %d ms status=%d\n' % (t, rng.choice(lv), rng.choice(mods), rng.randint(100, 120),
                                                                  rng.randint(1, 99999), rng.randint(1, 900), rng.choice((200, 200, 200, 404, 500)))
        out.append(line); size += len(line)
    return ''.join(out)[:n].encode()


def image(w, h, ncol):
    px = bytearray()
    for y in range(h):
        for x in range(w):
            px.append(((x // 7 + y // 5) ^ (x * y >> 6)) % ncol)
    return bytes(px)


def lzw(data, mcs, msb, early):
    """greedy LZW with a clear code when the dictionary is full; GIF (LSB) or TIFF (MSB, early change) form"""
    clear = 1 << mcs; eoi = clear + 1
    out = bytearray(); acc = 0; nb = 0

    def put(code, w):
        nonlocal acc, nb
        if msb:
            acc = ((acc << w) | code) & 0xFFFFFFFF; nb += w
            while nb >= 8:
                nb -= 8; out.append((acc >> nb) & 255)
        else:
            acc |= code << nb; nb += w
            while nb >= 8:
                out.append(acc & 255); acc >>= 8; nb -= 8

    def width(nxt):
        w = mcs + 1
        while w < 12 and nxt + early >= (1 << w):
            w += 1
        return w

    # the decoder adds an entry with every data code after the first since a clear, so the code with index k
    # (counted from that clear) is read while its next free entry is first + max(k - 1, 0)
    first = clear + 2
    d = {}; k = 0
    put(clear, width(first))
    i = 0
    while i < len(data):
        s = data[i:i + 1]; code = data[i]; j = i + 1
        while j < len(data) and (s + data[j:j + 1]) in d:
            s += data[j:j + 1]; code = d[s]; j += 1
        put(code, width(first + max(k - 1, 0)))
        if j < len(data):
            d[s + data[j:j + 1]] = first + k
        k += 1
        if first + k + early >= 4095 and j < len(data):
            put(clear, width(first + k - 1)); d = {}; k = 0
        i = j
    put(eoi, width(first + max(k - 1, 0)))
    if nb:
        put(0, 8 - nb)
    return bytes(out)


def gif(w, h):
    px = image(w, h, 16)
    data = lzw(px, 4, False, 0)
    sub = b''.join(bytes([len(data[i:i + 255])]) + data[i:i + 255] for i in range(0, len(data), 255)) + b'\0'
    pal = b''.join(bytes((i * 16, 255 - i * 16, (i * 37) & 255)) for i in range(16))
    return (b'GIF89a' + struct.pack('<HHBBB', w, h, 0xF3, 0, 0) + pal +
            b',' + struct.pack('<HHHHB', 0, 0, w, h, 0) + bytes([4]) + sub + b';')


def packbits(row):
    out = bytearray(); i = 0
    while i < len(row):
        r = 1
        while i + r < len(row) and r < 128 and row[i + r] == row[i]:
            r += 1
        if r >= 3:
            out += bytes([257 - r, row[i]]); i += r; continue
        j = i
        while j < len(row) and j - i < 128:
            if j + 2 < len(row) and row[j] == row[j + 1] == row[j + 2]:
                break
            j += 1
        out += bytes([j - i - 1]) + row[i:j]; i = j
    return bytes(out)


def tiff(w, h, comp):
    px = image(w, h, 200)
    rows = 16
    strips = []
    for y in range(0, h, rows):
        s = px[y * w:(y + rows) * w]
        strips.append(lzw(s, 8, True, 1) if comp == 5 else b''.join(packbits(s[k:k + w]) for k in range(0, len(s), w)))
    off = 8; offs = []
    for s in strips:
        offs.append(off); off += len(s)
    body = b''.join(strips)
    n = len(strips)
    oarr = off; off += 4 * n
    carr = off; off += 4 * n
    ifd = off
    tags = [(256, 3, 1, w), (257, 3, 1, h), (258, 3, 1, 8), (259, 3, 1, comp), (262, 3, 1, 1), (273, 4, n, oarr),
            (277, 3, 1, 1), (278, 3, 1, rows), (279, 4, n, carr)]
    out = b'II*\0' + struct.pack('<I', ifd) + body + struct.pack('<%dI' % n, *offs) + struct.pack('<%dI' % n, *map(len, strips))
    out += struct.pack('<H', len(tags))
    for t, ty, c, v in tags:
        out += struct.pack('<HHI', t, ty, c) + (struct.pack('<HH', v, 0) if ty == 3 and c == 1 else struct.pack('<I', v))
    return out + struct.pack('<I', 0)


def tarbz():
    b = io.BytesIO()
    with tarfile.open(fileobj=b, mode='w', format=tarfile.USTAR_FORMAT) as t:
        for k in range(2):
            d = bz2.compress(text(60000 + k * 1000), 9 - k * 4)
            ti = tarfile.TarInfo('m%d.txt.bz2' % k); ti.size = len(d); ti.mtime = 0
            t.addfile(ti, io.BytesIO(d))
    return b.getvalue()


inputs = {
    'l9.bz2': (bz2.compress(text(300000), 9), True),
    'l1.bz2': (bz2.compress(text(150000), 1), True),
    'multi.bz2': (bz2.compress(text(40000), 5) + bz2.compress(text(50000), 2), True),
    'members.tar': (tarbz(), True),
    'img.gif': (gif(300, 200), True),
    'lzw.tif': (tiff(256, 192, 5), True),
    'pb.tif': (tiff(256, 192, 32773), False),
    'random.bz2': (bz2.compress(bytes(rng.getrandbits(8) for _ in range(200000)), 9), False),
}


ENV_ON = dict(os.environ, KOLMO_REBUILD='1')
ENV_OFF = {k: v for k, v in os.environ.items() if k != 'KOLMO_REBUILD'}


def run(args, inp=None, on=True):
    return subprocess.run([K] + args, input=inp, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=ENV_ON if on else ENV_OFF)


def engine(frame):
    p = os.path.join(tmp, 'e.kolmo'); open(p, 'wb').write(frame)
    return run(['-l', p]).stdout.decode()


fail = 0
for name, (data, routed) in inputs.items():
    src = os.path.join(tmp, name); open(src, 'wb').write(data)
    f5 = run(['-5', '-T1', '-c', src]).stdout
    if 'rebuild' in engine(f5):
        print('FAIL %s: level 5 wrote a rebuild frame' % name); fail += 1
    size9 = None
    for lv in ('-9', '-U'):
        if 'rebuild' in engine(run([lv, '-T1', '-c', src], on=False).stdout):
            print('FAIL %s %s: a rebuild frame without KOLMO_REBUILD' % (name, lv)); fail += 1
        fr = [run([lv, '-T%d' % t, '-c', src]).stdout for t in (1, 4, 10)]
        if size9 is None: size9 = len(fr[0])
        elif len(fr[0]) > size9:
            print('FAIL %s -U: %d bytes, larger than -9 (%d)' % (name, len(fr[0]), size9)); fail += 1
        if not (fr[0] == fr[1] == fr[2]):
            print('FAIL %s %s: output depends on the thread count' % (name, lv)); fail += 1
        if ('rebuild' in engine(fr[0])) != routed:
            print('FAIL %s %s: %s' % (name, lv, 'not a rebuild frame' if routed else 'a rebuild frame')); fail += 1
        if routed and len(fr[0]) >= len(f5):
            print('FAIL %s %s: %d bytes, not below level 5 (%d)' % (name, lv, len(fr[0]), len(f5))); fail += 1
        p = os.path.join(tmp, 'f.kolmo'); open(p, 'wb').write(fr[0])
        for t in (1, 4):
            if run(['-d', '-c', '-T%d' % t, p]).stdout != data:
                print('FAIL %s %s: round trip -T%d' % (name, lv, t)); fail += 1
        if run(['-t', p]).returncode:
            print('FAIL %s %s: -t' % (name, lv)); fail += 1
        # damaged frames: an error, never a crash or a wrong output accepted
        for k in range(12):
            d = bytearray(fr[0]); i = rng.randrange(36, len(d)); d[i] ^= 1 << rng.randrange(8)
            open(p, 'wb').write(d)
            r = run(['-d', '-c', p])
            if r.returncode < 0 or (r.returncode == 0 and r.stdout != data):
                print('FAIL %s %s: damaged frame (byte %d): rc %d' % (name, lv, i, r.returncode)); fail += 1
                break
    f5d = os.path.join(tmp, 'f5.kolmo'); open(f5d, 'wb').write(f5)
    if run(['-d', '-c', f5d]).stdout != data:
        print('FAIL %s -5: round trip' % name); fail += 1
# memory (docs/ACCEPTANCE.md section 3c): with e, peak memory stays within -M (or the route declines and the file gets
# the plain level's frame). Under an explicit cap the route's budget is what the cap leaves beside the normal frame's
# encode estimate: at ultra with 256 MiB (ultra's floor) or 300 MiB that is less than its nested frame's 256 MiB, so
# it declines; with 512 MiB, and at -9 with ratio's floor (1 GiB), it runs. Every run's peak resident memory is read from wait4 and must be under
# its cap. Decoding: a codec-58 frame declares its figure in byte 11; -M at the figure decodes, one MiB below is a
# clean memory error (exit 1, nothing written).
STEPS = (1048576, 1143481, 1246975, 1359835, 1482911, 1617126, 1763488, 1923097)   # core/memory.c kmem_steps


def declared(frame):
    v = frame[11]
    return STEPS[v & 7] << (v >> 3) if v else 0


def run_peak(args, on=True):
    """(exit status, stdout, peak resident bytes of the child)"""
    out = os.path.join(tmp, 'peak.out')
    with open(out, 'wb') as fo:
        pr = subprocess.Popen([K] + args, stdout=fo, stderr=subprocess.DEVNULL, env=ENV_ON if on else ENV_OFF)
        _, st, ru = os.wait4(pr.pid, 0)
    peak = ru.ru_maxrss if sys.platform == 'darwin' else ru.ru_maxrss * 1024
    return os.waitstatus_to_exitcode(st), open(out, 'rb').read(), peak


src = os.path.join(tmp, 'l9.bz2'); data = inputs['l9.bz2'][0]
for args, cap, routed in ((['-U', '-M', '256M'], 256 << 20, False), (['-U', '-M', '300M'], 300 << 20, False),
                          (['-U', '-M', '512M'], 512 << 20, True), (['-9', '-M', '1G'], 1 << 30, True)):
    for t in (1, 4):
        rc, fr, peak = run_peak(args + ['-T%d' % t, '-c', src])
        if rc or ('rebuild' in engine(fr)) != routed:
            print('FAIL l9.bz2 %s -T%d: rc %d, %s' % (' '.join(args), t, rc, 'not a rebuild frame' if routed else 'a rebuild frame')); fail += 1
        if peak > cap:
            print('FAIL l9.bz2 %s -T%d: peak %d MiB over the cap' % (' '.join(args), t, peak >> 20)); fail += 1
        if fr != run(args + ['-T1', '-c', src]).stdout:
            print('FAIL l9.bz2 %s: -T%d differs from -T1' % (' '.join(args), t)); fail += 1
    p = os.path.join(tmp, 'm.kolmo'); open(p, 'wb').write(fr)
    if run(['-d', '-c', p]).stdout != data:
        print('FAIL l9.bz2 %s: round trip' % ' '.join(args)); fail += 1
    if routed:
        fig = declared(fr)
        for m, ok in ((fig, True), (fig - (1 << 20), False)):
            rc, out, peak = run_peak(['-d', '-c', '-M', str(m), p])
            if (rc == 0) != ok or (ok and out != data) or (not ok and (rc != 1 or out)):
                print('FAIL l9.bz2 %s: decode under -M %d (figure %d): rc %d' % (' '.join(args), m, fig, rc)); fail += 1
if fail:
    sys.exit('test_srb: %d failures' % fail)
print('stream rebuilds: ok (%d inputs: bzip2, GIF and TIFF LZW; PackBits and random bzip2 not routed; none without the switch)' % len(inputs))
