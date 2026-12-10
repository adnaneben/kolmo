#!/usr/bin/env python3
"""Columnar corpus (R16): Parquet, Arrow IPC (Feather) and ORC files written by pyarrow from public CSV tables and
seeded synthetic tables, in several writer settings. Fixed hash split: a dataset goes to holdout when the first
byte of sha256(dataset name) is even, so every variant of one table lands on the same side.

usage: python3.11 make_corpus.py <V> <outdir>     (needs pyarrow and numpy; installs nothing)
"""
import hashlib, os, sys
import numpy as np
import pyarrow as pa, pyarrow.csv as pcsv, pyarrow.parquet as pq, pyarrow.feather as pf, pyarrow.orc as po

V, OUT = sys.argv[1], sys.argv[2]


def csv(path, rows, delim=',', skip_comments=False):
    skip = 0
    if skip_comments:
        with open(path, 'rb') as f:
            for line in f:
                if not line.startswith(b'#'):
                    break
                skip += 1
    t = pcsv.read_csv(path, read_options=pcsv.ReadOptions(skip_rows=skip, block_size=1 << 24),
                      parse_options=pcsv.ParseOptions(delimiter=delim))
    return t.slice(0, rows)


def synth_sensor(n=400_000):
    r = np.random.default_rng(1)
    ts = 1_700_000_000_000 + np.cumsum(r.integers(900, 1100, n)).astype(np.int64)
    temp = 20 + np.cumsum(r.normal(0, 0.05, n))
    hum = np.clip(50 + np.cumsum(r.normal(0, 0.1, n)), 0, 100).round(1)
    dev = r.choice(['dev-%03d' % i for i in range(40)], n)
    ok = r.random(n) > 0.01
    v = r.integers(0, 4096, n).astype(np.int32)
    vm = [None if m else int(x) for x, m in zip(v, r.random(n) < 0.05)]
    return pa.table({'ts': ts, 'temp': temp, 'hum': hum, 'device': dev, 'ok': ok, 'adc': pa.array(vm, pa.int32())})


def synth_orders(n=300_000):
    r = np.random.default_rng(2)
    oid = np.arange(10_000_000, 10_000_000 + n, dtype=np.int64)
    cust = r.zipf(1.3, n).astype(np.int64) % 100_000
    qty = r.integers(1, 20, n).astype(np.int16)
    price = (r.lognormal(3, 1, n)).round(2)
    words = ['alpha', 'beta', 'gamma', 'delta', 'red', 'blue', 'green', 'large', 'small', 'box', 'cable', 'lamp']
    note = [' '.join(r.choice(words, r.integers(0, 6))) for _ in range(n)]
    day = pa.array(np.datetime64('2024-01-01') + r.integers(0, 366, n).astype('timedelta64[D]'))
    return pa.table({'order_id': oid, 'customer': cust, 'qty': qty, 'price': price, 'note': note, 'day': day})


DATASETS = {
    'owid_energy': lambda: csv(f'{V}/corpus/energy_test.csv', 10**9),
    'owid_wide': lambda: csv(f'{V}/corpus/wide_test.csv', 10**9, delim=';'),
    'owid_co2': lambda: csv(f'{V}/corpus-holdout/owid-co2-data.csv', 10**9),
    'ghcn_2024': lambda: csv(f'{V}/outreach-data/ghcn-by-year/2024.csv', 300_000),
    'gaia': lambda: csv(f'{V}/outreach-data/gaia/GaiaSource_000000-003111.csv', 15_000, skip_comments=True),
    'backblaze': lambda: csv(f'{V}/outreach-data/backblaze/2025-12-31.csv', 40_000),
    'synth_sensor': synth_sensor,
    'synth_orders': synth_orders,
}
PARQUET = [  # name, writer settings
    ('snappy', dict(compression='snappy')),
    ('none', dict(compression='none')),
    ('zstd', dict(compression='zstd')),
    ('gzip', dict(compression='gzip')),
    ('snappy_v2_nodict', dict(compression='snappy', data_page_version='2.0', use_dictionary=False)),
    ('none_nodict', dict(compression='none', use_dictionary=False)),
]


def side(name):
    return 'holdout' if hashlib.sha256(name.encode()).digest()[0] % 2 == 0 else 'dev'


for name, make in DATASETS.items():
    t = make()
    d = os.path.join(OUT, side(name))
    os.makedirs(d, exist_ok=True)
    for tag, kw in PARQUET:
        pq.write_table(t, os.path.join(d, f'{name}.{tag}.parquet'), **kw)
    pf.write_feather(t, os.path.join(d, f'{name}.uncompressed.feather'), compression='uncompressed')
    pf.write_feather(t, os.path.join(d, f'{name}.lz4.feather'), compression='lz4')
    try:
        po.write_table(t, os.path.join(d, f'{name}.zlib.orc'), compression='zlib')
        po.write_table(t, os.path.join(d, f'{name}.none.orc'), compression='uncompressed')
    except Exception as e:  # ORC lacks some Arrow types
        print('orc skipped', name, e, file=sys.stderr)
    print(name, side(name), t.num_rows, t.num_columns)
