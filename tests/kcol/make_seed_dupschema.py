#!/usr/bin/env python3
"""tests/kcol/seed_dupschema.parquet: a 64-byte file with Parquet magic whose footer carries the schema field twice.
The footer gate declines it (no column chunks), so the encoder treats it as an ordinary file; it is here because the
second schema used to replace the first without releasing it (a leak the nightly fuzz_kcol run found on 2026-12-17).
The CI fuzz steps run every tests/kcol/seed_* under LeakSanitizer. Standard library only.
usage: python3 tests/kcol/make_seed_dupschema.py tests/kcol"""
import os, struct, sys
root = bytes([0x48, 1, ord('r'), 0x15, 0x02, 0x00])              # SchemaElement: name "r", num_children 1
leaf = bytes([0x15, 0x02, 0x25, 0x00, 0x18, 1, ord('a'), 0x00])   # SchemaElement: type INT32, REQUIRED, name "a"
schema = bytes([0x2C]) + root + leaf                              # list header: 2 structs
footer = (bytes([0x15, 0x02])                                     # field 1: version 1
          + bytes([0x19]) + schema                                # field 2: schema (short form, delta 1)
          + bytes([0x09, 0x04]) + schema                          # field 2 again (long form: type 9, zigzag id 2)
          + bytes([0x00]))                                        # end of FileMetaData
body = b'PAR1' + bytes(64 - 12 - len(footer))                     # padding up to 64 bytes in all
open(os.path.join(sys.argv[1], 'seed_dupschema.parquet'), 'wb').write(body + footer + struct.pack('<I', len(footer)) + b'PAR1')
