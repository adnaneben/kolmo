"""Pinned development fixtures only. Write all outputs in private scratch."""
import csv
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import sys
import zlib

import background  # require background QoS under Darwin

if not __debug__:
    raise RuntimeError('assertions required')

prior = Path(__file__).resolve().parents[2] / 'phase4cdef'
sys.path[:0] = [str(prior / d) for d in ('pdf-repeat', 'pdf-budget')]
from cases import cases, noise, pack
from page import one_page

work = Path(sys.argv[1])
test = sys.argv[2]
source, result = work / 'input.pdf', work / 'encoded'
stats = ('bytes pdf declared scans extra_census blocked attempts swaps searches trials '
         'exact_hits krf_calls diff_hits compares compare_bound work work_limit waste layout '
         'writer_capacity ceiling rejected inflates inflated state pdx scratch '
         'streams matched rebuilt stored expanded reflate diff type1 fonts font_in font_out '
         'jpeg_seen jpeg jpeg_in jpeg_out lzw_seen lzw lzw_in lzw_out').split()
policies = ['first', 'reserve', 'repeat', 'half', 'fit']


def run(exe, action, mode, *args):
    command = [str(work / exe), action, str(source), str(result), str(mode), *map(str, args)]
    numbers = subprocess.check_output(command, text=True).strip().split(',')
    assert len(numbers) == len(stats)
    return dict(zip(stats, map(int, numbers)))


def digest(data):
    return sha256(data).hexdigest()


def wrapper(*parts):
    return b'%PDF-1.7\n' + b''.join(
        b'%d 0 obj\n<< /Length %d /Filter /FlateDecode >>\nstream\n' % (j, len(s))
        + s + b'\nendstream\nendobj\n' for j, s in enumerate(parts, 1)) + b'%%EOF\n'


def flush(data):
    c = zlib.compressobj(6)
    mid = len(data) // 2
    return c.compress(data[:mid]) + c.flush(zlib.Z_SYNC_FLUSH) + c.compress(data[mid:]) + c.flush()


b = b''.join(b'BT /F1 12 Tf %04d %04d Td (Invoice item %07d) Tj ET\n' %
             (i * 3 % 977, i * 7 % 349, i) for i in range(12500))
B = pack(b)
A = pack(bytes(1400000))
for _ in range(6):
    a = bytes(7 * len(wrapper(A, B)) + 2**20 - (len(b)-len(B)) // 2 + len(A))
    A = pack(a)
C = pack(b+b)
AB = wrapper(A, B)
both = len(AB) + len(a) - len(A) + len(b) - len(B)
original = {name: (doc, opts) for name, doc, opts in cases()}
docs = {name: data for name, (data, _) in original.items()}
docs.update(page=one_page(A, B), AB=AB, BA=wrapper(B, A), AC=wrapper(A, C),
            CA=wrapper(C, A), sync=wrapper(A, flush(b)),
            fixed=wrapper(A, pack(b, 6, zlib.Z_FIXED)),
            level9=wrapper(A, pack(b, 9)), level1=wrapper(A, pack(b, 1)),
            extra=wrapper(A, B, pack(bytes(64))),
            bad=wrapper(A, B[:-1] + bytes([B[-1] ^ 1])),
            chain=AB.replace(b'/Filter /FlateDecode', b'/Filter [/FlateDecode /RunLengthDecode]'),
            indirect=AB.replace(b'/Length %d' % len(B), b'/Length 17 0 R'),
            mismatched=AB.replace(b'/Length %d' % len(B), b'/Length 99'),
            ascii=AB.replace(b'/Filter /FlateDecode', b'/Filter [/ASCII85Decode /FlateDecode]'),
            unsupported=AB.replace(b'/Filter /FlateDecode', b'/Filter /JBIG2Decode'),
            mixed=AB[:-6] + b'3 0 obj\n<< /Length 1100 /Filter /DCTDecode >>\nstream\n'
                            + bytes(1100) + b'\nendstream\nendobj\n%%EOF\n')
# Repeated full-byte reflate streams, interrupted by other exact settings.
raw = noise('krf', 5300) + bytes(range(63))*160
F = flush(raw)
docs.update(interleaved=wrapper(*([F, pack(raw, 1), F, pack(raw, 9)]*4)),
            flushed=wrapper(*([F]*13)), long_diff=wrapper(*([flush(b)]*3)),
            many=wrapper(*([pack(raw), pack(raw, 9)]*300)),
            mixed_real=docs['other_encoders.pdf'] + docs['fonts.pdf'] + docs['dct.pdf'] +
                       wrapper(*([F, pack(raw)] * 4)))
# Real page layout in both directions. Verify attachments separately.
docs.update(reverse_page=one_page(B, A), ac_page=one_page(A, C))
assert digest(docs['page']) == 'b4d7f6cdb980f052faf8a62fc0f08851fd4d17702bd975bd4517d3643d207696'


def save(name, mode, data, opts, trace):
    data_out = result.read_bytes()
    assert len(data_out) == trace['bytes']
    item = dict(case=name, policy=mode, zlib=zlib.ZLIB_RUNTIME_VERSION, input=len(data),
                input_sha256=digest(data), output_sha256=digest(data_out), **opts, **trace)
    if mode.startswith('stock'):
        for key in stats[3:]:
            item[key] = ''
    writer.writerow(item.values())
    return data_out


def frames(name, threads, mib=512, historic=False, diagnostics=False):
    source.write_bytes(docs[name])
    sizes = {}
    configs = [('stock3', 3, 0), ('stockU', 10, 0), ('stockUe', 10, 1), ('fit', 10, 1)]
    if historic:
        configs.extend([('first', 10, 1), ('reserve', 10, 1)])
    if diagnostics:
        configs.extend([('half', 10, 1), ('repeat', 10, 1)])
    for mode, level, rebuild in configs:
        stock = mode.startswith('stock')
        args = [threads, mib << 20, level, rebuild]
        trace = run('stock' if stock else 'probe', 'encode',
                    0 if stock else policies.index(mode), *args)
        read = run('stock', 'decode', 0, *args)
        assert all(read[k] == trace[k] for k in stats[:3])
        opts = dict(threads=threads, cap=mib << 20, level=level, rebuild=rebuild)
        buf = save(name, mode, docs[name], opts, trace)
        sizes[mode] = len(buf)
        if mode == 'stockUe':
            ref = buf
        if rebuild:
            assert len(buf) <= sizes['stockU']
        if not stock and not trace['swaps'] and mode != 'reserve':
            assert buf == ref
        if mode == 'fit':
            assert len(buf) <= len(ref) and trace['scans'] <= 1
    print(name, threads, mib, sizes, flush=True)


batches = {
    'anchors': [('page', 1, 512, True), ('AB', 1, 512, True), ('BA', 1, 512, True),
                ('AC', 1, 512, True, True)],
    'threads': [(name, t) for t in (4, 10) for name in ('page', 'BA', 'AC')],
    'public': [(name, 1) for name in original if name.endswith('.pdf')],
    'settings': [(name, 1) for name in ('level1', 'level9', 'fixed', 'sync', 'reverse_page', 'ac_page')],
    'repeats': [(name, 1) for name in ('flushed', 'interleaved', 'mixed_real', 'three-way-churn')],
    'caps': [(name, 1, 256) for name in ('page', 'AC')] + [('page', 1, 260)],
    'declines': [(name, 1) for name in ('bad', 'chain', 'ascii', 'unsupported', 'mixed', 'indirect')],
}
if test in batches:
    with (work / (test+'.csv')).open('w', newline='') as out:
        writer = csv.writer(out, lineterminator='\n')
        writer.writerow('case policy zlib input input_sha256 output_sha256 threads cap level rebuild'.split() + stats)
        for args in batches[test]:
            frames(*args)


def layout(name, data, options):
    source.write_bytes(data)
    opts = {k: options.get(k, default) for k, default in
            zip(('gate', 'kinds', 'max_layout', 'inflate', 'reject'), (1024, 0, 0, 0, 0))}
    opts['max_layout'] = options.get('layout', opts['max_layout'])
    args = list(opts.values())
    baseline = run('stock', 'layout', 0, *args)
    base = result.read_bytes()
    records = {}
    for j, label in enumerate(policies):
        trace = run('probe', 'layout', j, *args)
        run('stock', 'check', 0)
        buf = save(name, label, data, opts, trace)
        if label != 'reserve' and not trace['swaps']:
            assert buf == base
            assert all(trace[k] == baseline[k] for k in stats[25:])
            if j and not trace['attempts']:
                assert trace['work'] == records['first']['work']
                assert trace['waste'] == records['first']['waste']
        if label != 'reserve':
            assert trace['scans'] == 1 and trace['compare_bound'] <= 3 * len(data)
            assert trace['stored'] >= baseline['stored']
            assert trace['rebuilt'] >= baseline['rebuilt']
        if trace['swaps']:
            assert trace['attempts'] == trace['swaps'] == 1
            assert baseline['stored'] * 8 < len(data) <= trace['stored'] * 8
            assert trace['rebuilt'] == baseline['rebuilt'] == 1
        records[label] = trace
    old, half, fit = (records[k] for k in ('reserve', 'half', 'fit'))
    print(name, 'stored', baseline['stored'], old['stored'], half['stored'], fit['stored'],
          'swaps', fit['swaps'], 'memo', fit['exact_hits'], fit['diff_hits'], flush=True)
    if name == 'AC':
        assert old['scans'] == 2 and not old['stored']
        assert half['stored'] == len(A) and fit['stored'] == len(C)
    if name in ('page', 'AB', 'AB-1'):
        assert old['scans'] == 2 and half['stored'] == fit['stored'] == len(B)
    if name in ('AB+0', 'AB+1', 'BA+0', 'BA+1'):
        assert not fit['attempts'] and fit['stored'] == len(A) + len(B)
    if name in ('bad', 'chain', 'indirect', 'mismatched', 'ascii', 'unsupported', 'mixed', 'extra'):
        assert not fit['attempts']
    if name.endswith('.pdf'):
        assert not fit['diff_hits'] and not fit['exact_hits']
    if name in ('collision-churn', 'three-way-churn'):
        assert fit['compares'] > fit['exact_hits']
    if name == 'work-stop':
        assert fit['work'] > fit['work_limit'] and fit['streams'] == 76


def attachments():
    with (work / 'attachments.csv').open('w', newline='') as f:
        write = csv.writer(f, lineterminator='\n').writerow
        write(['case', 'pages', 'attachment', 'zlib_bytes', 'raw_bytes', 'raw_sha256'])
        for name, parts in [('page', (A, B)), ('reverse_page', (B, A)), ('ac_page', (A, C))]:
            source.write_bytes(docs[name])
            info = subprocess.check_output(['pdfinfo', source], text=True, env=dict(os.environ, LC_ALL='C'))
            assert next(row.split()[1] for row in info.splitlines() if row.startswith('Pages:')) == '1'
            for k, part in enumerate(parts, 1):
                target = work / 'attachment'
                target.unlink(missing_ok=True)
                subprocess.run(['pdfdetach', '-save', str(k), '-o', target, source], check=True)
                raw = target.read_bytes()
                assert raw == zlib.decompress(part)
                write([name, 1, k, len(part), len(raw), digest(raw)])


if test == 'layouts':
    attachments()
    with (work / 'layouts.csv').open('w', newline='') as out:
        writer = csv.writer(out, lineterminator='\n')
        writer.writerow('case policy zlib input input_sha256 output_sha256 gate kinds max_layout inflate reject'.split() + stats)
        for name, data in docs.items():
            layout(name, data, original[name][1] if name in original else {})
        for name in ('AB', 'BA'):
            for delta in (-1, 0, 1):
                layout(name + '%+d' % delta, docs[name], dict(layout=both + delta))
        for name, options in [('gate-off', dict(gate=len(A)+1)), ('trial', dict(reject=1)),
                              ('mask', dict(kinds=63)), ('limited', dict(inflate=len(a)-1)),
                              ('small', dict(layout=len(AB)+len(b)-len(B)-1))]:
            layout('AB-' + name, AB, options)


if test == 'proof':
    # A separate ablation. The first five policies and stock controls are
    # unchanged. Test the sixth option where the exact-only trial declined.
    with (work / 'proof.csv').open('w', newline='') as out:
        writer = csv.writer(out, lineterminator='\n')
        writer.writerow('case policy zlib input input_sha256 output_sha256 threads cap level rebuild'.split() + stats)
        for name in ('sync', 'page', 'AC', 'BA'):
            data = docs[name]
            source.write_bytes(data)
            opts = dict(threads=1, cap=512 << 20, level=10, rebuild=1)
            buffers = {}
            for label, mode in [('stockUe', 0), ('reserve', 1), ('fit', 4), ('proved', 5)]:
                trace = run('stock' if mode == 0 else 'probe', 'encode', mode, *opts.values())
                run('stock', 'decode', 0, *opts.values())
                buffers[label] = save(name, label, data, opts, trace)
            assert buffers['proved'] == buffers['reserve' if name == 'sync' else 'fit']
            assert len(buffers['proved']) <= len(buffers['stockUe'])
            assert trace['scans'] == 1 and trace['reflate'] == (name == 'sync')
            print('proof', name, *map(len, buffers.values()), flush=True)

    d = b + b + b[:len(b)//4]
    D = flush(d)
    data = wrapper(A, D)
    source.write_bytes(data)
    net = len(data) + len(d) - len(D)
    assert net > len(data) + len(a) - len(A)
    ref = run('probe', 'layout', 5, 1024, 0, 0, 0, 0)
    assert ref['swaps'] and ref['reflate'] and 0 < ref['diff'] <= 256
    with (work / 'diff_boundary.csv').open('w', newline='') as out:
        writer = csv.writer(out, lineterminator='\n')
        writer.writerow('case policy zlib input input_sha256 output_sha256 gate kinds max_layout inflate reject'.split() + stats)
        for delta in (-1, 0, 1):
            opts = dict(gate=1024, kinds=0, max_layout=net+ref['diff']+delta, inflate=0, reject=0)
            first = run('stock', 'layout', 0, *opts.values())
            expected = result.read_bytes()
            assert first['stored'] == len(A)
            trace = run('probe', 'layout', 5, *opts.values())
            run('stock', 'check', 0)
            buf = save('diff%+d' % delta, 'proved', data, opts, trace)
            assert trace['krf_calls'] == 1 and trace['swaps'] == (delta >= 0)
            assert trace['stored'] == (len(D) if delta >= 0 else len(A))
            if delta < 0:
                assert buf == expected
            print('diff boundary', delta, opts['max_layout'], trace['stored'], trace['diff'], flush=True)


if test == 'sanitize':
    with (work / 'layouts.csv').open() as f:
        layouts = {(r['case'], r['policy']): r for r in csv.DictReader(f)}
    with (work / 'diff_boundary.csv').open() as f:
        edges = {r['case']: r for r in csv.DictReader(f)}
    d = b + b + b[:len(b)//4]
    with (work / 'sanitized.csv').open('w', newline='') as out:
        writer = csv.writer(out, lineterminator='\n')
        writer.writerow('case policy zlib input input_sha256 output_sha256 gate kinds max_layout inflate reject'.split() + stats)
        for name, mode in [('AB', 4), ('BA', 4), ('AC', 4), ('sync', 4), ('sync', 5),
                           ('diff-1', 5), ('diff+0', 5), ('interleaved', 4),
                           ('type1-context', 4), ('three-way-churn', 4)]:
            if name in edges:
                data, expected = wrapper(A, flush(d)), edges[name]
            else:
                data = docs[name]
                expected = layouts[name, 'reserve' if mode == 5 else 'fit']
            opts = dict(gate=1024, kinds=0, max_layout=int(expected['max_layout']), inflate=0, reject=0)
            source.write_bytes(data)
            trace = run('sanitized', 'layout', mode, *opts.values())
            run('stock', 'check', 0)
            label = 'proved' if mode == 5 else 'fit'
            buf = save(name, label, data, opts, trace)
            assert trace['scans'] == 1 and digest(buf) == expected['output_sha256']
            print('sanitized', name, label, trace['attempts'], trace['swaps'], flush=True)
