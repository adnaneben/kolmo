#!/usr/bin/env python3
"""Small Parquet and Arrow IPC (Feather) files for the columnar route's tests and fuzz seeds (tests/kcol/seed_*). Seeded; pyarrow only.
usage: python3.11 tests/kcol/make_seeds.py tests/kcol"""
import sys, os
import pyarrow as pa, pyarrow.parquet as pq
D = sys.argv[1]
n = 800
t = pa.table({
    'id': pa.array(range(n), pa.int64()),
    'small': pa.array([i % 7 for i in range(n)], pa.int32()),
    'f': pa.array([i * 0.25 for i in range(n)], pa.float64()),
    'g': pa.array([None if i % 5 == 0 else float(i) / 3 for i in range(n)], pa.float32()),
    's': pa.array(['name-%d' % (i % 50) for i in range(n)]),
    'txt': pa.array([None if i % 11 == 0 else 'row %d of the table' % i for i in range(n)]),
    'b': pa.array([i % 3 == 0 for i in range(n)]),
    'fl': pa.array([bytes([i % 256] * 4) for i in range(n)], pa.binary(4)),
    'lst': pa.array([[i, i + 1] if i % 4 else None for i in range(n)], pa.list_(pa.int32())),
})
for tag, kw in [('snappy', dict(compression='snappy')), ('none', dict(compression='none')),
                ('v2', dict(compression='snappy', data_page_version='2.0', use_dictionary=False)),
                ('nodict', dict(compression='none', use_dictionary=False, data_page_size=4096)),
                ('gzip', dict(compression='gzip'))]:
    pq.write_table(t, os.path.join(D, f'seed_{tag}.parquet'), row_group_size=300, **kw)
# Snappy chunks beside gzip and uncompressed ones in one file: the route keeps the gzip pages as they are (form 0)
pq.write_table(t, os.path.join(D, 'seed_mixed.parquet'), row_group_size=300,
               compression={'id': 'snappy', 'small': 'gzip', 'f': 'snappy', 'g': 'none', 's': 'gzip', 'txt': 'snappy',
                            'b': 'none', 'fl': 'snappy', 'lst': 'gzip'})
import pyarrow.feather as pf
pf.write_feather(t.drop_columns(['fl']), os.path.join(D, 'seed_arrow.feather'), compression='uncompressed', chunksize=250)
pf.write_feather(t.drop_columns(['fl']), os.path.join(D, 'seed_arrow_lz4.feather'), compression='lz4', chunksize=250)
