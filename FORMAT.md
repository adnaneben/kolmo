# Kolmo frame format, container version 12

Status: **normative** for the container layer and for the coders and transforms of sections 14-24, version 12, as written and read by
Kolmo 0.0.1 and 0.0.2.
Compatibility promise: [COMPATIBILITY.md](COMPATIBILITY.md). Detailed history of versions 1 to 11 and design notes:
[SPEC.md](SPEC.md).

This document has these parts.

- **Container layer** (sections 1 to 12): complete. A decoder can be written from this text alone up to the point
  where it hands a block payload to a coder. It covers the header, the block index, the checksums, the plan prefix,
  the transform flags, stored blocks, the nesting of video frames, container extensions and the stream wrapper.
  `tests/format_reference.py` is an independent Python implementation of this layer, written from this text. It
  checks every frame of the frozen corpus and the `kolmo_khash64` test vectors.
- **Coder and transform payloads** (section 8): a registry of every identifier with the status of its specification.
  Payloads without a section here are specified in [SPEC.md](SPEC.md), with the reference implementation at tag
  `v0.0.2` deciding what SPEC.md leaves open (section 13).
- **Kolmo's own coders and the simpler transforms** (sections 14 to 21): khuf (27), krans, KLZ (28), KLZH (29),
  KLZH2 (32) and KLZMA (24); the byte-plane shuffle and x86 filter inverses; the line-class, word, log-template and
  minified-JSON inverses. `tests/coder_reference.py` is an independent Python decoder written from these sections. It decodes
  every block and graph leaf of the frozen corpus that uses them.
- **Block sorting, kimg and context mixing** (sections 22 to 24): codecs 18, 31, 7, 17 and 25, each with its own
  independent Python decoder (`tests/bwt_reference.py`, `tests/kimg_reference.py`, `tests/cm_reference.py`).
- **Columnar frames** (section 27): codec 57, written from 0.0.3 on and only with the rebuild switch at ultra
  (`-Ue`). `tests/kcol_reference.py` is its independent Python decoder.

Throughout, *must* and *must not* are requirements on a conforming decoder or encoder.

## 1. Conventions

- All multi-byte integers are unsigned and little-endian unless a section says otherwise.
- Offsets are in bytes from the start of the frame.
- `u8`, `u32` and `u64` are 1-, 4- and 8-byte unsigned integers.
- `low32(x)` is `x mod 2^32`.
- Arithmetic on 64-bit values is modulo 2^64.
- `a × b → 128` is the full 128-bit product of two 64-bit values.

## 2. Primitives

### 2.1 CRC-32C

The CRC-32C (Castagnoli) of RFC 3720. It uses:
- the reflected polynomial `0x82F63B78`;
- initial value `0xFFFFFFFF`;
- a final XOR with `0xFFFFFFFF`.

The check value of the ASCII bytes `123456789` is `0xE3069283`. `crc32c(A ‖ B)` is the CRC of A followed by B.

### 2.2 kolmo_khash64

`khash64(p, n, seed)` maps `n` bytes and a 64-bit seed to 64 bits. Words are read little-endian: `r64(i)` is the `u64`
at byte `i` of `p`, and `r32(i)` the `u32`.

Constants:

```
G  = 0x9E3779B97F4A7C15
P1 = 0xD6E8FEB86659FD93
fold(a, b) = low64(a × b → 128) XOR high64(a × b → 128)
aval(h)    = h ^= h >> 32; h *= P1; h ^= h >> 32; h *= P1; h ^= h >> 32; return h
mix64(z)   = z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9; z = (z ^ z >> 27) * 0x94D049BB133111EB; return z ^ z >> 31
K0[i]      = mix64((i + 1) * G)            for i = 0 .. 15
```

Algorithm, with `L = n * G` and `S = seed * P1`:

1. **n ≤ 16.** Set `a` and `b` by length:

   | length | a | b |
   |---|---|---|
   | n ≥ 8 | `r64(0)` | `r64(n − 8)` |
   | 4 ≤ n < 8 | `r32(0)` | `r32(n − 4)` |
   | 1 ≤ n < 4 | `p[0] | p[n >> 1] << 8 | p[n − 1] << 16` | 0 |
   | n = 0 | 0 | 0 |

   Return `aval(fold(a ^ K0[0] ^ S, b ^ K0[1] ^ L) ^ seed ^ n)`.
2. **17 ≤ n ≤ 64.**
   - Start with `h = fold(r64(0) ^ K0[0] ^ S, r64(8) ^ K0[1]) + fold(r64(n−16) ^ K0[2], r64(n−8) ^ K0[3] ^ L)`.
   - If n > 32, add `fold(r64(16) ^ K0[4], r64(24) ^ K0[5] ^ S) + fold(r64(n−32) ^ K0[6], r64(n−24) ^ K0[7])`.
   - Return `aval(h ^ seed ^ n)`.
3. **n > 64.**
   - Key: `K[i] = K0[i] + S` for even `i` and `K0[i] − S` for odd `i` (i = 0..15), then `K[16 + i] = K[i]` for i = 0..7.
   - Lanes: `acc[i] = K[8 + i] ^ K[i]` for i = 0..7.
   - A *stripe* at offset `o` with rotation `t` does, for each lane i = 0..7: `v = r64(o + 8i)`, `d = v ^ K[t + i]`,
     `acc[i] += low32(d) * (d >> 32) + v`, where the product is a 32×32→64-bit product.
   - Let `ns = (n − 1) / 64` (integer division) and `s = 0`.
     - While `s + 16 ≤ ns`: run the stripes at `(s + t) * 64` with rotation `t`, for t = 0..15. Then scramble every
       lane, `acc[i] = (acc[i] ^ acc[i] >> 47 ^ K[8 + i]) * 0x9E3779B1`, and set `s += 16`.
     - While `s < ns`: run the stripe at `s * 64` with rotation `s mod 16`, then `s += 1`.
   - Tail: run the stripe at `n − 64` with rotation `ns mod 16`. It overlaps the previous stripe when n is not a
     multiple of 64.
   - Final: `h = L ^ seed`; for i = 0, 2, 4, 6: `h += fold(acc[i] ^ K[8 + i], acc[i+1] ^ K[9 + i])`; return `aval(h)`.

`tests/khash64_vectors.txt` lists `n seed khash64` for 31 lengths and 3 seeds. Every length class and the 1 KiB
scramble are covered. The input byte `i` is `(31 i + 7) mod 256`.

The format uses only the low 32 bits of khash64, with these seeds:

| Use | Seed |
|---|---|
| block checksums | `0x637a6e31` |
| block checksums in a frame with flag bit 0 | `0x637a6e31 ^ u32(plan bytes)` |
| codec 5's payload hash | `0x62736331` |
| column-split table segments | `0x74626c63` |
| DDP1 chunk checks | `0x64647031` |

## 3. Frame layout

```
+----------------+-------------------------+----------------------------+----------------------------+
| header (32 B)  | block index (16 B each) | block payloads, in order   | extensions (optional, §9)  |
+----------------+-------------------------+----------------------------+----------------------------+
```

The payload of block *i* starts at `32 + 16·nblocks + Σ_{j<i} comp[j]` and is `comp[i]` bytes long. Blocks cover the
original data in order: block *i* decodes to bytes `Σ_{j<i} raw[j]` up to `Σ_{j≤i} raw[j]` of the original. Blocks are
independent, so a decoder may decode them in any order or in parallel, and may decode only the blocks that overlap a
requested byte range.

## 4. Header (32 bytes)

| Off | Size | Field | Value in version 12 |
|---|---|---|---|
| 0 | 4 | magic | ASCII `CZN1` |
| 4 | 1 | version | 12 |
| 5 | 1 | mode | 0 to 5: the mode the encoder ran in (rt, fast, eco, hc, max, ultra). Its effects on decoding: the working-set bound of graph blocks (§11), and context-mixing graph leaves are valid only under mode 5 (§7.4) |
| 6 | 4 | reserved | written as 0; ignored by decoders |
| 10 | 1 | flags | bit 0: block checksums cover the stored payload (§5.1). Bits 1 to 7: 0 |
| 11 | 1 | memd | declared decode working set per block (§11); 0 = not declared |
| 12 | 8 | orig | original length in bytes; below 2^63 |
| 20 | 4 | nblocks | number of blocks (0 for empty input) |
| 24 | 4 | block | nominal block size; informational |
| 28 | 4 | crc | CRC-32C of header bytes 0..27 followed by the whole block index |

**How a decoder reads the version byte.**
- 12: read the frame.
- 1 to 11: refuse it as *legacy*. These are frames of earlier Kolmo builds, which used library codecs and other hashes.
- Anything else: refuse it as *corrupt*.
- A file that starts with `CZC1` is also legacy.

The version is checked before any checksum.

Reserved fields that decoders ignore can never carry information a decoder needs. A later feature that needs new
information signals it with an identifier that 0.0.2 decoders refuse (COMPATIBILITY.md).

## 5. Block index

`nblocks` entries of 16 bytes follow the header.

| Off | Size | Field | Meaning |
|---|---|---|---|
| 0 | 4 | raw | decoded length of the block |
| 4 | 4 | comp | stored length of its payload |
| 8 | 4 | checksum | §5.1 |
| 12 | 1 | codec | §8 |
| 13 | 1 | tflag | the transform applied before the coder (§6.2) |
| 14 | 2 | reserved | written as 0; ignored by decoders |

A decoder must refuse the frame, before decoding any block, if any of these holds:
- the index does not fit in the input;
- the CRC does not match;
- `Σ raw ≠ orig`;
- a payload extends past the input;
- a stored block (codec 0) has `comp ≠ raw + 4`;
- `memd` is declared and some block's buffers (§11) exceed it.

### 5.1 Block checksum

- **Flag bit 0 clear:** `checksum = low32(khash64(decoded block, 0x637a6e31))`, checked after the block is decoded.
- **Flag bit 0 set** (written at level 1): `checksum = low32(khash64(payload[4..comp), 0x637a6e31 ^ u32(payload[0..4))))`,
  checked before the block is decoded. `u32(payload[0..4))` is the plan prefix read as a little-endian `u32`.

A mismatch is a checksum error. A decoder must never return the bytes of a block whose checksum fails.

## 6. Block payload

### 6.1 Plan prefix

Every payload starts with 4 bytes `t, a, b, c`, the **plan**. `t` is the plan type (below); `a`, `b` and `c` are its
parameters. Unless a codec in §7 says otherwise, the rest of the payload is:

```
meta (0, 4, 8 or 4·(c+1) bytes, by tflag) | coded stream
```

A decoder must refuse `t > 12`, plan type 11 with `b > 15` or `c ≠ 0`, and plan type 12 outside a PDF frame (§7.8).

| t | Plan | Allowed tflag | Meta | Transformed length bound |
|---|---|---|---|---|
| 0 | none | 0 | — | — |
| 1 | typed transpose of delimited text (a: delimiter, c + 1: columns) | 0, 1, 2 | `4·(c+1)`: column sizes, `u32` each (tflag 1 or 2) | raw |
| 2 | byte-plane shuffle (a: element width 2, 4 or 8; b: channels 1-8; c: delta) | 0, 1 | — | raw |
| 3 | table | 0, 3 (table v1), 4 (table v2), 13 (column-split, §20.10) | 4: transformed length | raw + 16384 (tflag 3); raw + ⌊raw/8⌋ + 16384 (tflag 4) |
| 4 | log templates (a: tokenizer, 0 words, 1 JSON, 2 minified JSON) | 0, 5, 10 | 4 (tflag 5); 8 (tflag 10) | raw + 16384 |
| 5 | 16-bit image | 0, 6 | 4 | raw + 16384 |
| 6 | fixed-size records | 0, 7 | 4 | raw + 16384 |
| 7 | x86 call/jump filter (a, b, c: ignored, §19.3) | 0, 8 | — | in place |
| 8 | word dictionary | 0, 9 | 4 | raw + 16384 |
| 9 | kolmo graph (codec 12 only, §7.4) | 0 | — | — |
| 10 | line classes | 0, 12 | 4 | raw + 16384 |
| 11 | ARM64 branch filter (a, b: page phase) | 0, 14 | — | in place |
| 12 | PDF frame (codec 20 only, §7.8) | 15 | — | §7.8 |

**Rules for tflag.**
- tflag 0 means the plan was chosen but no transform was applied. The coded stream decodes to the block itself.
- Any other combination of plan type and tflag must be refused.
- The *transformed length* is the `u32` meta field of tflags 3-7, 9, 10 and 12. A value above the bound must be
  refused.
- tflag 10 also carries a second `u32`: the number of newlines the encoder inserted. They are removed after the
  inverse transform (SPEC.md, *JSON*).

### 6.2 Decoding a block of the general form

1. Read the plan and the meta.
2. Decode the coded stream with the block's codec (§8), to the transformed length or, with no transform, to `raw` bytes.
3. Undo the transform named by `tflag`, giving exactly `raw` bytes.
   - tflags 8 and 14 work in place on the decoded block.
   - The ARM64 inverse is specified in SPEC.md, *ARM64 branch filter*, the byte-plane shuffle in §19.1, the x86
     filter in §19.3, and the inverses of tflags 1, 2, 4, 5, 6, 7, 9, 10 and 12 in §20.
   - The other inverses are in the reference implementation (§13).
4. Verify the checksum (§5.1).

## 7. Blocks with their own layout

### 7.1 Stored (codec 0)

The plan must be `0,0,0,0`, tflag 0 and `comp = raw + 4`. The payload after the plan is the block's bytes.

### 7.2 Self-contained coders (codecs 16, 19, 26, 31)

- The plan must be `0,0,0,0` and tflag 0. One exception: codec 19 also allows plan `0,1,0,0`.
- The payload after the plan is the coder's stream, which decodes to exactly `raw` bytes.
- For codec 19 with plan `0,1,0,0` (AIFF), the decoder then byte-swaps the 16-bit samples back (SPEC.md, *Audio
  blocks of AIFF files*).

### 7.3 Video frame (codec 20)

A frame whose single block has codec 20 is a video frame. It is subject to these rules:
- `nblocks = 1`, `raw = orig`, flag bit 0 clear and tflag 0 (tflag 15 makes it a PDF frame, §7.8; any other tflag is corrupt);
- the plan is `0,0,0,0`;
- the rest of the payload is a complete nested version-12 frame, whose last payload ends exactly at the end of the
  block;
- no block of that nested frame may name a whole-frame codec: 20, 53, 54, 57 or 58 (no recursion; ids 57 and 58 are
  refused there even by a decoder that does not read them).

The nested frame decodes to the kvid layout, which the kvid inverse turns back into the original Y4M bytes (SPEC.md,
*Video frames*). The outer block's checksum covers the original. Codec 20 anywhere else is corrupt.

A frame whose single block has codec 57 (columnar) follows the same rules, with the columnar layout in place of the
kvid layout (section 27); its nested frame is neither a video nor a columnar frame, and the frame must declare its
working set (section 27.4). Codec 57 anywhere else is corrupt.

### 7.4 Graph block (codec 12)

Codec 12 must have plan type 9 and tflag 0, and plan type 9 must have codec 12. The payload after the plan is a graph
program: nodes, and leaves coded by leaf codecs. Its layout is in SPEC.md, *Kolmo graph blocks*. A decoder must refuse
a node or leaf codec it does not know.

Context-mixing leaves (codecs 7, 17 and 25, also as a sub-stream codec of a PLANES or ZRUN leaf) are written only by
ultra level 2, whose header mode is 5. In a frame whose header mode is not 5 a decoder must refuse them. Decoders
before the Unreleased fix accepted them under any mode, so a frame's mode said nothing about its decode cost; no
encoder wrote such a frame. With this rule a frame of modes 0 to 4 never runs a context-mixing coder.

### 7.5 SQLite frame (codec 53)

A frame whose single block has codec 53 is a SQLite frame (Unreleased). It follows the rules of §7.3 (one block,
`raw = orig`, flag bit 0 clear, tflag 0, plan `0,0,0,0`, the rest a nested version-12 frame, ending at the end of
the block and holding no whole-frame codec). It decodes to the **layout** below, at most `3·raw + 2^20` bytes, which the
inverse turns back into the database; the outer block's checksum covers the database. Codec 53 anywhere else is
corrupt, a graph leaf (§7.4) included: the codec table has no function for it, and only the frame decoder runs it.
The encoder (`src/transforms/sqlite.c`) writes it only behind the `e` switch at ultra (`-Ue`, the opt-in bit
`KOLMO_T_REBUILD`; ultra+ includes it); without it no level writes codec 53. It does so when the
inverse of its layout gives back the input exactly, a size probe of the layout is at most 0.90 of the database's, and
the frame is smaller than the frame of the normal path, which is coded first: a database never comes out larger than
on the normal path. A decoder accepts it under any mode.

`tests/sqlite_reference.py` is an independent Python decoder written from this section. It rebuilds every codec-53
frame of the frozen corpus (`tests/v12/codecs/sqlite/`) byte for byte, and checks that damaged layouts are refused.

**Layout.** Integers of the header are little-endian. `uv` is LEB128: 7 bits a byte from the lowest, at most 10
bytes, the value modulo 2^64. A read past its bound fails, and so does the layout.

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | `KSQL` |
| 4 | 1 | version 1 |
| 5 | 1 | flags, 0 to 3: bit 0 `f4`, integers 0 and 1 take serial types 8 and 9 (schema format 4); bit 1 `wal`, the original is a write-ahead log |
| 6 | 1 | `log2(P)`, 9 to 16: the page size `P` |
| 7 | 1 | 8: the number of classes |
| 8 | 4 | `hn`, 80 ≤ `hn` ≤ the layout length: bytes of header, group table and directory; the streams start here |
| 12 | 4 | `npages` ≥ 1, with `npages · P = raw`, or with `wal` `32 + npages · (P + 24) = raw` |
| 16 | 64 | 8 × `u64`: bytes of each class, in order; each at most the layout length, and they sum to the layout length − `hn` |
| 80 | | the group table: `ng uv` (≤ 1024), then `ng` keys `uv` |
| | | the directory: `ns uv`, then `ns` entries `id uv`, `mode u8`, `len uv` |

Every `uv` of the group table and the directory lies before `hn`.

- **Group table.** A key is at most `0x107FF`: `kind = key >> 16` (0 table, 1 index) and `ncols = key & 0xFFFF` ≤
  2047. No (`kind`, `ncols`) appears twice, and Σ(`ncols` + 1) ≤ 262144. Group `g` is the `g`-th key.
- **Directory.** `ns` is at most a third of the bytes between the end of `ns` and `hn`. In an entry, `mode` lies before
  `hn`, and `1 ≤ len` ≤ the layout bytes not yet given to earlier streams. The streams lie back to back from `hn`, in
  directory order, and end exactly at the end of the layout. After the last entry the offset is exactly `hn`. An
  `id` below 23 names a global stream. Ids 23 to 63 are refused. An `id` of 64 or more is `64 + (g·2048 + c)·8 + k`:
  stream `k` (≤ 5) of column `c − 1` of group `g` (`g < ng`, `c ≤ ncols`). `c = 0` is the rowid and has `k = 1`
  only. No `id` appears twice, and a float stream (`k = 2`) has a length that is a multiple of 8.
- **Order and modes.** Each stream has the class of the table below. The directory is ordered by class, and within a
  class by strictly increasing `id`. Its lengths summed per class equal the header's. A value stream has `mode` 0 or 1,
  and a byte stream has `mode` 0.

| id / k | Stream | Class | Kind |
|---|---|---|---|
| 0 | page kind: 0 bytes, 1 b-tree, 2 overflow, 3 overflow filled by a record | 0 | bytes |
| 1, 6 | b-tree flag (2, 5, 10, 13); fragmented bytes | 0 | bytes |
| 2, 3, 4, 5 | cell count; cell offset − predicted; content start − lowest cell offset; first freeblock | 0 | values |
| 7, 8 | child page numbers (each page's right child before its cells' children); table interior keys | 0 | values |
| 9, 10 | per table / index cell: column count + 1, or 0 for a cell kept as bytes | 0 | values |
| 11, 12, 13, 14 | payload length, rowid (cells kept as bytes); serial types of type code 6; overflow pointers | 0, 2, 0, 0 | values |
| 15, 16, 17, 18 | payload bytes of cells kept as bytes; the 100-byte header; residue; pages kept as bytes | 5, 0, 6, 7 | bytes |
| 19, 20 | overflow page: next pointer − (page index + 2); its other `P − 4` bytes | 0, 7 | values, bytes |
| 21 | `wal`: the log's 32-byte header, then each frame's 24-byte header | 0 | bytes |
| 22 | the unused bytes of the last page of each chain filled by a record | 6 | bytes |
| k 0 | type codes, one byte per column value | 1 | bytes |
| k 1 | integers (and rowids for `c = 0`) | 2 | values |
| k 2, 3, 5 | floats (8 big-endian bytes); text; blobs | 3, 4, 5 | bytes |
| k 4 | text and blob lengths | 2 | values |

**Reading a stream.** Every stream is read from its start, in the order the rebuild below asks for its contents.
- A byte read of `k` bytes fails when fewer than `k` are left.
- A value read takes one `uv` `u` (failing at the stream's end), and `v = (u >> 1) xor −(u & 1)` as a signed 64-bit
  number. In mode 1 the value is the stream's previous value plus `v`, modulo 2^64, read as signed; the previous
  value starts at 0.
- A global stream that is not in the directory is empty: a read of 0 bytes succeeds and any other read fails. A
  group stream that is not in the directory fails every read, of 0 bytes too.
- Each value read below has a range, and a value outside it is refused.

**Records** (SQLite file format §2.1). A SQLite varint holds an unsigned 64-bit value in 1 to 9 bytes: the smallest
number of big-endian 7-bit groups with the high bit set on all but the last, and when 9 bytes are needed, 8 groups
of 7 bits then one whole byte. The record of group `g` is built column by column. For each column, one byte from the
column's stream `k 0` is its type code:

| Type code | Serial type | Body |
|---|---|---|
| 0 | 0 (NULL) | none |
| 1 | an integer `v` from `k 1`: `8 + v` when `f4` and `v` is 0 or 1; else 1, 2, 3, 4 or 5 when −2^7 ≤ `v` < 2^7, −2^15 ≤ `v` < 2^15, −2^23 ≤ `v` < 2^23, −2^31 ≤ `v` < 2^31 or −2^47 ≤ `v` < 2^47, else 6 | the low `w` bytes of `v` (two's complement), big-endian; `w` is 1, 2, 3, 4, 6, 8 for serial types 1 to 6 and 0 for 8 and 9 |
| 2 | 7 | 8 bytes from `k 2` |
| 3 | 13 + 2·`L` | the bytes of `k 3` up to its next newline (0x0A), `L` of them; the newline is read and not kept. It fails when `k 3` is at its end or has no newline left |
| 4 | 13 + 2·`L` | a length `L` from `k 4` (0 ≤ `L` ≤ `raw`), then `L` bytes of `k 3` |
| 5 | 12 + 2·`L` | a length `L` from `k 4` (0 ≤ `L` ≤ `raw`), then `L` bytes of `k 5` |
| 6 | `s` from global stream 13, 1 ≤ `s` ≤ 11 and `s` ≠ 7 | for `s` ≤ 6 an integer from `k 1`, coded as for type code 1 with the width of `s`; none for 8 to 11 |
| other | refused | |

`H` is the total length of the serial-type varints. The header size `hs` is `H + l` for the smallest `l` in 1 to 9
whose varint `H + l` takes `l` bytes. The record is the varint of `hs`, then the serial-type varints in column order,
then the bodies in column order. A record longer than `raw` is refused, and so is any part of it that is longer
than `raw`.

**Local part** (SQLite file format §1.6, with usable size `U = P`). `X = U − 35` for table b-trees and
`⌊(U − 12)·64/255⌋ − 23` for index b-trees. `M = ⌊(U − 12)·32/255⌋ − 23`. A payload of `p` bytes keeps
`local(p) = p` locally when `p ≤ X`. Otherwise it keeps `K = M + (p − M) mod (U − 4)` when `K ≤ X`, else `M`.

**Rebuild.** The output is `raw` bytes. With `wal`, its first 32 bytes come from stream 21. Page `pg` (from 0) lies at
`pg·P`, or with `wal` at `32 + pg·(P + 24) + 24`, after its frame header.

*Pass A.* For each page in order:
- With `wal`, first its frame header: 24 bytes from stream 21.
- Then a kind byte from stream 0:
  - **Kind 0:** the page is `P` bytes from stream 18.
  - **Kinds 2 and 3:** refused on page 0 and with `wal`. Otherwise a value `d` from stream 19, in [−2^33, 2^33];
    the next pointer `d + pg + 2` must lie in [0, 2^32 − 1] and is written as a big-endian `u32` at the page's
    start. For kind 2, the other `P − 4` bytes come from stream 20. A kind-3 page gets its other bytes in pass B.
  - **Kind 1:** nothing in this pass.
  - **Any other kind** is refused.

*Pass B.* For each page of kind 1, in order:
1. **Header offset.** The b-tree header starts at `h = 100` on page 0, else at `h = 0`. With `wal` the rule is
   different: `h = 100` when the first `u32` (big-endian) of the frame header is 1. When `h = 100`, the page's first
   100 bytes come from stream 16.
2. **B-tree header.**
   - Read the flag `f`, one byte from stream 1, which must be 2, 5, 10 or 13. Interior pages are 2 and 5, index
     pages are 2 and 10. The header takes 12 bytes on interior pages and 8 on leaves.
   - Read the cell count `nc` from stream 2 (0 to 65535), the fragmented bytes (one byte from stream 6) and the
     first freeblock from stream 5 (0 to 65535).
   - Write, big-endian: `f` at `h`, the freeblock at `h + 1`, `nc` at `h + 3` and the fragmented bytes at `h + 7`.
   - Interior pages also take a right child from stream 7 (0 to 2^32 − 1), written at `h + 8`.
   - The cell pointer array ends at `pe = h + 12 or 8 + 2·nc`, and `pe` ≤ `P`. Bytes `[0, pe)` count as covered.
   - Set `prev = P` and `low = P`.
3. **Cell bytes.** Each cell `i`, from 0, is built first:
   - On interior pages it starts with a child page number from stream 7 (0 to 2^32 − 1), 4 bytes big-endian.
   - On `f = 5` the cell then holds the varint of a key from stream 8, taken as unsigned 64-bit.
   - Any other page reads a count `k` from stream 9 (table) or 10 (index), 0 to 2048.
     - **`k` > 0.** Group (index ? 1 : 0, `k − 1`) must exist. On `f = 13`, first read a rowid from that group's
       stream (`c = 0`, `k 1`). Then build the record, of `pl` bytes.
     - The cell takes `varint(pl)`, then on `f = 13` `varint(rowid)`, then the first `local(pl)` bytes of the
       record.
     - When `local(pl) < pl` a pointer `q` from stream 14 (0 to 2^32 − 1) follows as 4 bytes big-endian. The
       local bytes plus that pointer must fit in `P` minus the cell's bytes so far.
     - The rest of the record then fills the chain from page `q` (counted from 1), repeating while bytes remain:
       - page `q` must lie in 2 to `npages` and be a kind-3 page not yet filled;
       - its bytes from offset 4 get the next `m = min(rest, P − 4)` bytes, and the page counts as filled;
       - when the rest is used up, the page's other `P − 4 − m` bytes come from stream 22;
       - the next `q` is the page's next pointer.
     - **`k` = 0.** The payload length `pl` comes from stream 11 (0 to 2^40). The cell takes `varint(pl)`, then on
       `f = 13` the varint of a rowid from stream 12, then `local(pl)` bytes from stream 15 (the same fit rule), then
       when `local(pl) < pl` a pointer from stream 14 (0 to 2^32 − 1). No chain is filled.
4. **Cell placement.** `z` is the cell's length, at most `P`. `pred = prev − max(z, 4)`, or 0 when that is
   negative.
   - A delta from stream 3 (−65536 to 65536) gives `off = pred + delta`, with `pe ≤ off < P` and `off + z ≤ P`. No
     byte of `[off, off + z)` may already be covered.
   - The cell is written at `off` and its bytes count as covered. `off` is written big-endian at `h + 12 or 8 + 2i`.
   - Then `prev = off` and `low = min(low, off)`.
5. **Content start.** A value from stream 4 (−65535 to 65535), plus `low mod 65536`, must lie in 0 to 65535. It is
   written at `h + 5`.
6. **Residue.** The bytes of `[pe, P)` not covered, taken in order, come from stream 17.

At the end no kind-3 page may be left unfilled, and every stream in the directory must be consumed exactly.

### 7.6 Font frame (codec 54)

A frame whose single block has codec 54 is a font frame (route R19, `src/transforms/font.c`; written only at ultra with the
rebuild switch `e`, KOLMO_T_REBUILD: `-Ue`; read always). The rules of §7.3 apply,
with one difference: after the plan the payload is one or more complete nested version-12 frames, one directly after
the other (at most 24), each ending inside the block and none holding a whole-frame codec (§7.3). Their decoded bytes, concatenated, are the font layout; the
font inverse turns it back into the original file. The outer block's checksum covers the original.

The layout is `"KFT1"`, uv `n` (the original size), uv `23` (the stream count), uv lengths of the 23 streams, then the
streams in that order (uv: LEB128, at most 10 bytes). Streams: 0 structure, 1 gaps, 2 stored tables, 3-13 glyf (kind
byte per glyph; contour counts; contour point counts; flag bytes; coordinate bytes point by point; instruction
lengths; instruction bytes; composite records; stored bounding boxes; stored padding; stored glyphs and the bytes
after the last glyph), 14-15 hmtx (advance widths; side-bearing mode and exceptions), 16-21 CFF (INDEX regions;
element kind; operand counts and operators; operand bytes; hint masks; stored bytes), 22 patches. The structure stream
gives the kind (sfnt, TTC, bare CFF), every table extent with its length and transform (0 stored, 1 glyf with its loca
extent, format, glyph count and alignment, 2 loca rebuilt from glyf, 3 hmtx with its glyf extent, metric and glyph
counts, 4 CFF, 5 head with a computed checksum adjustment), the TTC header, each table directory (version, tags,
extent ids) and the file order of headers, directories and extents with the gap before each (zero padding to 4 bytes,
or stored bytes). The decoder writes every table, then the directories with computed searchRange fields, offsets,
lengths and checksums, then head.checkSumAdjustment, and applies the patch list (uv count, then uv skip, uv length and
bytes per patch) last. Any count, length or offset that does not fit the output or its stream makes the frame corrupt.

Memory: the header's declared figure (byte 11) covers the nested frames' largest figure plus the frame's own buffers,
the layout and twice the original size. A decoder refuses a font frame whose own buffers exceed the declared figure,
decodes the nested frames within what the figure leaves beside them, and builds the layout's tables of extents, fonts,
records and items within what it leaves beside the layout and the output (each count is also bounded by the bytes the
structure stream has left). A frame that breaks any of these is corrupt.

### 7.7 Stream-rebuild frame (codec 58)

*Written by the R17 lane build at levels 8, 9 and ultra when the opt-in bit `KOLMO_T_REBUILD` is set (no level sets it);
not written by 0.0.2.* A frame whose single block has codec 58
follows the rules of a video frame (§7.3): `nblocks = 1`, `raw = orig`, flag bit 0 clear, tflag 0, plan `0,0,0,0`, and
the rest of the payload is a complete nested version-12 frame, ending at the end of the block and holding no
whole-frame codec (§7.3). The nested frame decodes to an *SRB1 layout* of at most `64 · raw + 2 MiB`
bytes (a larger one is corrupt); the outer block's checksum covers the original. The outer header's memory figure
(byte 11) is at least the nested frame's figure + `2 · raw` + the layout's length + `4 · recipe_length` (one stream's
parameters) + 32 MiB (the rebuilding coders); a frame declaring less is corrupt. A decoder checks this sum without the
recipe's share against the figure and its own limit before allocating the layout, and with it once the layout is
decoded, before the rebuild.

```
layout  := "SRB1" uvarint(recipe_length) recipe body
recipe  := uvarint(count) record{count}           (exactly recipe_length bytes)
record  := uvarint(gap) uvarint(decoded_length) kind u8 parameters
body    := ( gap bytes, decoded_length bytes ){count} tail
```

uvarints are little-endian base 128 in their shortest form. The original is, for each record, its gap bytes, then the
stream that the record's kind and parameters make from its decoded bytes; then the tail. Any record that does not
fit (a count, length or parameter out of range, a stream that cannot be made, an output longer than `raw`) is corrupt.

| kind | stream | parameters |
|---|---|---|
| 1 | bzip2 stream | `level | flags << 4` (level 1-9; flag 1: code lengths up to 20, flag 2: input given with `BZ_FINISH`), uvarint(n), n × (uvarint(block − previous block), uvarint(original pointer)) |
| 2 | GIF image data: sub-blocks and their 0 terminator | form u8 (0: 255-byte sub-blocks, the last one shorter; 1: uvarint(k) and k sizes 1-255), then LZW parameters |
| 3 | LZW stream (TIFF strip or tile) | LZW parameters |
| 4 | PackBits stream (TIFF strip or tile) | PackBits parameters |
| 5 | PSD/PSB RLE image data: the row byte-count table (big-endian, `width` 2 or 4 bytes per row), then the rows | uvarint(rows), uvarint(row length), width u8, PackBits parameters (rows are coded one by one) |

**bzip2 (kind 1).** The stream is what libbzip2 1.0.x (1.0.3 and later; 1.0.0-1.0.2 with flag 1) writes for the
decoded bytes with `blockSize100k = level`, given as one `BZ_RUN` input followed by `BZ_FINISH` (flag 2: the whole input
given with `BZ_FINISH`, as `BZ2_bzBuffToBuffCompress` does, so that a block filled by the last byte also takes the
pending run). Every choice is libbzip2's: blocks of `100000 · level − 19` bytes after the first run-length stage, the
move-to-front and RUNA/RUNB stage, 2-6 tables chosen by the number of symbols, the initial partition, four refinement
passes over 50-symbol groups, code lengths by `BZ2_hbMakeCodeLengths` with maximum 17 (20 with flag 1), canonical codes,
and the bit layout. The rotations of a block are sorted exactly; among equal rotations the order is that of the
suffixes of the block written twice, and the listed blocks (counted from 0) take the listed original pointer instead.
`src/algo/kbz2.c` is the reference.

**LZW (kinds 2 and 3).** Parameters: `variant | mcs << 4` (variant 0: GIF, codes packed from the least significant
bit; 1: most significant bit first with early change, TIFF and PDF EarlyChange 1; 2: most significant bit first, PDF
EarlyChange 0; mcs 2-8, 8 unless GIF), flags u8 (1: an end code follows, 2: literal base), pad u8, uvarint(c) and c
uvarint clear counts, uvarint(e) and e × (uvarint(index − previous index), uvarint(code)), uvarint(t) and t tail bytes.
With `clear = 2^mcs`, codes `clear` and `clear + 1` are the clear and end codes and the dictionary starts at
`clear + 2`; it gains one entry per data code after the first since the last clear, up to 4096 entries. A code is
written with `w` bits, the smallest `w ≥ mcs + 1` (at most 12) with `next + e < 2^w`, where `next` is the next free
entry before the code and `e` is 1 for variant 1, else 0. Before each data code, and after the last, a clear code is
written while the number of data codes since the previous clear (or the start) equals the next clear count. The data
code is the longest dictionary string that matches the input (literal base: the input byte), unless the next exception
has this code's index (all data codes counted from 0), in which case it is the exception's code. Then the end code if
flag 1, then the bits left in the last byte set to `pad`, then the tail. `src/algo/klzw.c` is the reference.

**PackBits (kinds 4 and 5).** Parameters: mode u8. Modes 2 and 3 are the reference encoder with minimum run `m`: at
each position, a run of at least `m` equal bytes (at most 128) is written as `257 − r` and the byte; otherwise a
literal of the following bytes up to the next such run, at most 128, as `length − 1` and the bytes. Mode 0 is followed
by uvarint(h) and the h header bytes in order: each header is written with the data it implies (h < 128: h + 1 literal
bytes; h > 128: one byte repeated 257 − h times; 128: nothing). For kind 4, headers of 128 left after the last data are
written at the end. `src/algo/kpackbits.c` is the reference.
### 7.8 PDF frame (codec 20 with tflag 15, plan type 12)

*Written at ultra with the rebuild switch only (`-Ue`, `KOLMO_T_REBUILD`; docs/ACCEPTANCE.md 3c), and only when it is
no larger than the frame ultra writes without the switch; not written by 0.0.2.* A frame whose single block has codec 20 and tflag 15 is a PDF frame (0.0.3; earlier version-12 decoders refuse codec 20
with a tflag). It is subject to these rules:
- `nblocks = 1`, `raw = orig`, flag bit 0 clear;
- the plan is `12,a,0,0`, where `a` names what the recipe holds: bit 0 set exactly when a record has kind 2, bit 1
  exactly when a record has kind 3, the other bits zero (a reader counts the decoding work from it without decoding the layout; a plan that
  disagrees with the recipe is corrupt). Plan type 12 and tflag 15 occur nowhere else: any other block with either
  is corrupt;
- the rest of the payload is a complete nested version-12 frame whose payloads end exactly at the end of the outer
  block (no byte after them, none missing), and which has no block of a whole-frame codec: not codec 20, and not the
  ids 53, 54, 57 and 58 held for other routes that write whole frames (`codec_is_whole_frame`, `src/codecs/codec.h`);
- the nested frame's original, the **PDX1 layout**, is at least 6 and at most `16·orig + 2097152` bytes long.

The nested frame decodes to the layout, and the layout's inverse (below) gives the original, which must be exactly
`orig` bytes. The outer block's checksum covers the original. The declared working set (§11) counts the nested
frame's figure plus `orig`, the layout's length and the recipe's scratch figure (below; 2 MiB at least). A decoder
checks this before it allocates: a frame that declares nothing, or less than the nested frame's figure plus `orig`,
the layout's length and the scratch figure, is corrupt.

**Decode memory, threads and limits** (not part of the format: what this decoder does; issue
[#146](https://github.com/adnaneben/kolmo/issues/146) tracks lowering it). The declared figure is the working set of
one worker: one nested block at a time, the layout, the output and one rebuild of the recipe's largest stream. With
more threads the decoder runs more at once, as far as its memory limit allows: the nested frame's blocks decode side
by side (each with its own model tables, as in any frame of several blocks), and the streams are then rebuilt by up to
one worker per thread, each needing the scratch figure again, in batches held in buffers until they are written in
order. So peak memory grows with the thread count, up to the limit: without `-M` the limit is the default (`auto`,
half of RAM), and a 4.5 MB PDF whose ordinary ultra frame decodes in about 160 MiB at any thread count took 927 MiB
with ten threads (timing verdict s35). Under an explicit limit (`-M`, `kolmo_decode_limits.max_memory`) at or above
the declared figure the decoder takes fewer blocks and workers at once and stays within it; under the declared figure
it refuses the frame before allocating anything or writing output (`KOLMO_ERR_MEMORY`; the command line exits 1 and
names the figure it needs). Frames, and the output, are the same at any thread count and limit.

**PDX1 layout.** `uvarint` is a little-endian base-128 integer of at most 64 bits in its shortest form (no final zero
group except for the value 0); any other encoding is corrupt.

```
"PDX1" | uvarint R (≥ 1) | recipe (R bytes) | body
recipe = uvarint count | count records, which fill the recipe exactly
record = uvarint gap | uvarint ulen | kind u8 | parameters | L1, L2 (flag 16 only) | flen (flag 32 only)
```

The inverse walks the body once. For each record in order it copies `gap` body bytes to the output, then takes the
next `ulen` body bytes (the *content*; `ulen ≤ 25165824`) and writes the stream the record describes. The low four
bits of the kind byte are the kind; bit 4 (16) is the Type 1 flag and bit 5 (32) the font flag (below; never both,
and neither with kinds 3 and 4); bits 6-7 are zero. After the last
record the rest of the body is copied. A record that reaches past the body, or an output that is not `orig` bytes, is
corrupt.

| kind | Parameters | Stream written |
|---|---|---|
| 0 | `level \| strategy << 4` (u8), `memLevel` (u8), `windowBits` (u8) | the bytes zlib 1.2.12 `deflate()` writes for the content in one call with `Z_FINISH`, after `deflateInit2(level, Z_DEFLATED, windowBits, memLevel, strategy)`: zlib header, deflate blocks, Adler-32 |
| 1 | `windowBits \| FLEVEL << 4 \| extra << 6` (u8, bit 7 clear), uvarint `B` | a zlib stream of stored blocks of `B` bytes (below) |
| 2 | uvarint `D` (≥ 3), then `D` bytes, the *diff* | the zlib stream that the reconstruction of `src/algo/kreflate.c` (`kolmo_reflate_zlib_rebuild`) gives for the content and the diff: any encoder's deflate stream, described as its differences from a reference encoder |
| 3 | uvarint `olen` (64 ≤ `olen` ≤ 25165824, `ulen < olen`) | the `olen` bytes that the JPEG codec (kjpg, `src/codecs/kjpg.c`) decodes from the content: a DCTDecode stream, that is, a JPEG file. The Type 1 flag is not allowed |
| 4 | uvarint `P` (≥ 3), then `P` bytes, the *parameters* | the LZW code stream (LZWDecode) that `klzw_encode` of `src/algo/klzw.c` writes for the content under the parameters. The Type 1 flag is not allowed |
| 5-15 | — | reserved (other descriptions of a stream, each with its own parameters); corrupt today |

Kind 0: `level` 1-9, `memLevel` 1-9, `windowBits` 9-15, `strategy` 0 (default), 1 (`Z_FILTERED`, levels 4-9 only),
2 (`Z_HUFFMAN_ONLY`, level 1 only), 3 (`Z_RLE`, level 1 only) or 4 (`Z_FIXED`); anything else is corrupt. The stream
is a function of the content and these four values: `deflate.c` and `trees.c` of zlib 1.2.12 are the normative
definition, and `src/algo/pdfflate.c` is a transcription of them that links no zlib (`tests/pdfflate/` holds streams
written by zlib 1.2.12 at each strategy).

Kind 1: `windowBits` 8-15, `B` 1-65535. The stream is the two-byte zlib header with `CINFO = windowBits − 8`, the
given `FLEVEL`, no dictionary and the `FCHECK` that makes it a multiple of 31; then stored blocks, each
`BFINAL` (one byte, 0 or 1), `LEN` and `~LEN` (`u16` little-endian) and `LEN` content bytes, where `LEN` is the lesser
of `B` and the content left; then the content's Adler-32, big-endian. The final block is the first one that leaves no
content (`extra = 0`), or the first one with `LEN < B` (`extra = 1`: an empty final block follows a content that is a
multiple of `B`).

Kind 2: the diff is `CMF`, `FLG` (the stream's two header bytes), a byte 0 or 1, four Adler-32 bytes when that byte
is 1 (else the checksum is the content's own), then the deflate diff, whose layout the head of `src/algo/kreflate.c`
defines (magic `0xD1`, the reference parameters, the deflate length, a range-coded body). The stream is the header,
the reconstructed deflate bytes and the checksum; it is at most `2·ulen + 4096` bytes, and a diff that names more, or
that does not rebuild, is corrupt.

**Type 1 flag (16).** After the kind's parameters come two uvarints `L1` and `L2`, with `ulen ≤ 4194304`,
`L1 ≤ ulen` and `L2 ≤ ulen − L1`. The content is a Type 1 font program whose eexec section, bytes `[L1, L1 + L2)`, is
held decrypted. Before the stream is written, the inverse restores it in a copy of the content, in two steps. With
`P` the section:
1. *Charstrings.* Scan `P` from `pos = 0` for the first index `j ≥ pos` where `P[j..j+4)` is `" RD "` or `" -| "`.
   Let `k` be the start of the run of decimal digits that ends at `j` (at most 7 digits, none before `pos`). If the
   run is empty, or `k = pos`, or `P[k−1]` is not a space, continue the scan at `j + 1`. Otherwise the digits give
   `len`; if `len` exceeds the bytes after `j + 4` the scan ends; else encrypt `P[j+4 .. j+4+len)` with key 4330 and
   continue with `pos = j + 4 + len`.
2. *eexec.* Encrypt all of `P` with key 55665.

Encrypting bytes `p₀ p₁ …` with key `r`: `c = p XOR (r >> 8)`, then `r = ((c + r)·52845 + 22719) mod 65536`, for each
byte in order (Adobe Type 1 Font Format, chapter 7). Every byte string is valid: the step is a bijection.

Kind 3: the content is a kjpg stream as the head of `src/codecs/kjpg.c` defines it (parts of version, flags, counts
and range-coded metadata and coefficients; the same stream is the payload of a codec-52 block where that codec is
registered). A content that does not decode to exactly `olen` bytes is corrupt.

Kind 4: the parameters are the record `src/algo/klzw.h` defines: `variant | mcs << 4` (variant 1: codes from the most
significant bit with the early width change of TIFF and PDF; 2: the same without it, PDF's `/EarlyChange 0`; any
other variant is corrupt here), flags, the padding bits, the positions of the clear codes, the codes that depart from
the greedy encoder, and the bytes after the code stream. They must fill the `P` bytes exactly and fit the content.

**Font flag (32).** After the kind's parameters comes uvarint `flen` (12 ≤ `flen` ≤ 25165824). The content is the
layout (`"KFT1"`) that the font table transform of `src/transforms/font.c` gives for an sfnt, TTC or bare CFF font
program of `flen` bytes. The inverse rebuilds the program (`kfont_inv`; a layout that does not give exactly `flen`
bytes is corrupt) and the kind then writes the stream for the program in place of the content: wherever a kind
above says `ulen` for the size of what it compresses, read `flen`.

**Scratch figure.** 2 MiB; plus, when any record has kind 2, 2 MiB and 12 bytes per byte of (the largest kind-2
`ulen` + 1); plus the largest `ulen` of a record with the Type 1 flag; plus the largest, over the kind-3 records, of
the codec's working memory for the content (`kjpg_need`) plus `olen`. A kind-3 content with no valid stream header
is corrupt. Plus the largest, over the kind-4 records, of 1 MiB + `5·ulen` + `4·P`. Plus the largest, over the records with the
font flag, of 1 MiB + `4·flen` (and for a kind-2 record with the flag, `flen` stands for `ulen` in its term).

An encoder may describe a stream only when the inverse reproduces it byte for byte; which streams it describes (the
gate on stream size, the levels and the kinds of PDF it routes, which fonts it decrypts) is its own choice and does not affect decoding.

## 8. Codec registry

### 8.1 Block and leaf codecs

These are the codec ids of version 12. *Written* means the 0.0.2 encoder writes the id with default options or a
documented CLI option. *Read only* means it decodes the id but does not write it. An id not in this table must be
refused (corrupt).

| Id | Name | Where | 0.0.2 | Payload specification |
|---|---|---|---|---|
| 0 | STORE | block, leaf | written | §7.1 |
| 5 | BSC (libbsc 3.4.0 block format) | block, leaf | read only | SPEC.md *Entropy coders*; `src/codecs/bwt.c` |
| 7 | CM (context mixing, models 1-4) | block, leaf | written (ultra) | **§24** |
| 12 | GRAPH | block | written | SPEC.md *Kolmo graph blocks* |
| 14 | RANS (order 0) | leaf | written | SPEC.md *Leaf codec 14*; `src/codecs/rans.c` |
| 15 | NPLANE | leaf | written (`--native-leaf`) | SPEC.md *Leaf codec 15* |
| 16 | FQFAM (FASTQ family) | block | written (ultra) | SPEC.md *FASTQ family blocks*; `src/codecs/fastq.c` |
| 17 | CMI (context mixing, image model) | block | written (ultra) | **§24** |
| 18 | BWT (Kolmo block sorting) | block, leaf | written | **§22** |
| 19 | AUD (kaud, 16-bit PCM) | block | written | SPEC.md *Audio blocks*; `src/codecs/audio.c` |
| 20 | VID (a layout + nested frame: kvid, or PDX1 with tflag 15) | block | written | §7.3, §7.8; SPEC.md *Video frames*; `src/codecs/video.c`, `src/algo/pdfflate.c` |
| 21 | PLANES | leaf | written | SPEC.md *Format 2*; `src/codecs/planes_leaf.c` |
| 23 | ZRUN | leaf | written | SPEC.md *Format 2*; `src/codecs/zrun_leaf.c` |
| 24 | KLZMA | block, leaf | written | **§21** |
| 25 | CMP (context mixing over parts) | block | written (ultra) | **§24** |
| 26 | GR6 (GR6+ line-structured text) | block | written (ultra) | SPEC.md *GR6+ blocks*; `src/codecs/gr6.c` |
| 27 | KHUF (Kolmo Huffman) | leaf | written | **§15** |
| 28 | KLZ (byte-aligned LZ77) | block, leaf | written (level 1) | **§17** |
| 29 | KLZH (LZ77 + Huffman) | block, leaf | read only | **§18.5** |
| 31 | KIMG (8-bit images) | block | written (levels 8, 9, ultra) | **§23** |
| 32 | KLZH2 (LZ77 + Huffman or static rANS per stream) | block, leaf | written (levels 2-7) | **§18**, with krans §16 and khuf §15 |
| 52 | KJPG (JPEG files and streams) | block | written from 0.0.3 (ultra, JPEG files with a restart interval); 0.0.1 and 0.0.2 refuse it | **§26** |
| 53 | SQLITE (SQLite database frame) | frame | written (`-Ue`: ultra with `KOLMO_T_REBUILD`; Unreleased) | **§7.5**; `src/transforms/sqlite.c` |
| 54 | FONT (font layout + nested frames) | block | written (Unreleased: `-Ue`, the rebuild switch KOLMO_T_REBUILD, TrueType fonts only) | §7.6; `src/transforms/font.c` |
| 56 | KMP3 (MPEG audio Layer III recoding) | block | written (ultra) | **§25**; `src/codecs/mp3.c` |
| 58 | SRB (stream-rebuild frame: bzip2, LZW, PackBits) | block | written (`e`, `KOLMO_T_REBUILD`, at levels 8, 9, ultra; kinds 1-3, 4-5 read) | **§7.7** |
| 57 | KCOL (Parquet and Arrow IPC files: a column layout in a nested frame) | the only block of a frame | written (ultra with the rebuild switch, `-Ue`) | **§27**; `src/codecs/kcol.c`, `src/algo/snappy.c` |

**Retired ids, never valid in version 12:**
- 1-4, 6, 13 and 22 were library codecs of versions 1 to 11;
- 8-11 are experimental codecs of builds made with `-DKOLMO_FRONTIER`, outside this format;
- 30 is held for a later khuf.

Ids 14, 15, 21, 23 and 27 are valid only as graph leaves, 20 only as in §7.3, 53 only as in §7.5, 54 only as in §7.6, 57 only as in §27 and 58 only as in §7.7; a graph leaf naming any of them is corrupt in every mode. (Decoders before the Unreleased fix
also accepted 14 and 27 as block codecs; no encoder writes them there.)

### 8.2 Other identifiers

The following identifiers are specified in SPEC.md and keep the meanings given there:
- graph node ids 1-7;
- the CM model nibbles and their registry;
- the BWT stream flags;
- the plan parameters of each transform.

A decoder must refuse a value that section does not assign.

### 8.3 Column-split table blocks

Plan type 3 with tflag 13 is written only on request (`KOLMO_T_COLUMNS`, used by indexed archives). Its payload is
specified in §20.10.

## 9. Container extensions

Bytes after the last payload must be either nothing or extension sections followed by a trailer:

```
section := tag[4] | length u64 | body[length] | crc32c(tag ‖ length ‖ body) u32
trailer := "KEXT" | 1 u8 | 0 u8 0 u8 0 u8 | count u32 | sections_length u64 | crc32c(first 20 trailer bytes) u32
```

- The trailer is the last 24 bytes of the frame (of the file, for a file of one frame; section 10.1).
- `sections_length` must equal the number of bytes between the last payload and the trailer, and the sections' lengths
  must add up to it exactly. A decoder checks this, and the trailer's CRC, before decoding the frame.
- A section's CRC is checked by the feature that reads that section.
- Block decoding never depends on extensions, and a damaged extension is an error only for the feature that reads it.
- Tags in use: `IDX1` (column and row index) and `DDP1` (chunk store). Both are specified in SPEC.md, *Container
  extensions*.

## 10. Stream wrapper (`CZNS`)

For bounded memory and pipes (`--stream`), a stream wraps complete frames:

```
"CZNS" | 1 u8 | 0 u8 0 u8 0 u8 | segment_bytes u32 | ( length u64 | frame[length] )* | 0 u64
```

- Each frame is an independent version-12 frame of one segment of the input. The original is the frames' originals
  concatenated.
- A zero length ends the stream.
- A decoder tells a stream from a frame by the first four bytes.
- The version byte must be 1; a decoder refuses any other value.
- The three reserved bytes are written as 0 and **ignored by decoders**, as the reserved header and index bytes of
  frames are (COMPATIBILITY.md, "Rules for changing the format", rule 2). They can never carry something a decoder needs.
- `segment_bytes` is informational: the segment size the encoder used. Decoders do not read it (each frame carries its
  own sizes), so any value, 0 included, is valid.

### 10.1 Files of several members

A file (or a pipe) is one or more **members** one after another, decoded in order. The original is the members'
originals concatenated. This is the rule of gzip, xz and zstd (RFC 8878 section 3.1), so `cat a.kolmo b.kolmo` and
appended outputs (`kolmo -c x >> a.kolmo`, `kolmo --stream -c x >> a.kolmo`) decode to the inputs concatenated.

- A member is a `CZNS` stream (this section), or a `CZN1` frame with its container extensions, if any (section 9).
- A stream member ends at its zero length. A frame member ends after its last payload, unless the next bytes start an
  extension section: it then ends after the `KEXT` trailer that closes its sections. Its trailer is therefore the last
  24 bytes of that member, not necessarily of the file.
- After a member there is either nothing, or the next member, which starts with `CZN1` or `CZNS`.
- **Any other bytes after a member are an error** (corrupt): stray bytes, a zero length with no stream before it, a
  member cut short. A decoder never stops at the end of a member and ignores what follows.
- The library's one-frame calls (`kolmo_decompress`, `kolmo_check_frame`, `kolmo_read_range`) take exactly one frame
  and refuse anything after it. `kolmo_stream_decompress` and the CLI (`-d`, `-t`, `-l`) read every member.
- Before this rule was written down (0.0.2 and earlier), decoders stopped at a stream's terminator and returned
  success without reading the rest; a frame followed by a stream was refused. Files of several members written by any
  release decode in full with a decoder that follows this section.

## 11. Decode working set (header byte 11)

When `memd` is not zero, the declared bytes are `steps[memd mod 8] << (memd >> 3)`, where:

```
steps = 1048576, 1143481, 1246975, 1359835, 1482911, 1617126, 1763488, 1923097
```

This gives about 2^(memd/8) MiB.

- **Buffer floor.** Every block needs at least `2·raw + ⌊raw/8⌋ + 16384 + 1 MiB` for its buffers. A frame where that
  figure exceeds the declared bytes for some block must be refused.
- **Codec working set.** A decoder may also refuse a block whose codec working set exceeds the declaration (SPEC.md,
  *Decode working set*), and should refuse before allocating it.
- **Mode byte.** The declaration covers the context-mixing graph leaves only in frames whose mode byte is 5 (ultra).
- **Declared memory is never needed for correctness.** A decoder that ignores `memd` decodes every valid frame
  correctly. (A columnar frame must declare it and a decoder refuses one that does not: section 27.4.)
- **Encoders.** The encoder writes the smallest `memd` whose declared bytes are at least the largest per-block figure.

## 12. Conformance

**A conforming decoder must:**
- decode every frame of `tests/v12` to its original;
- refuse every frame that breaks a rule of sections 4 to 11, with an error;
- read a file of several members to the end, and refuse bytes after a member that start no member (section 10.1);
- never return bytes from a block that fails its checksum, or from a frame whose header or index fails.

Errors fall into five classes:
- corrupt;
- checksum;
- legacy;
- a caller's limit;
- memory.

**A conforming encoder** writes only identifiers this document assigns, and frames that pass `tests/format_reference.py`.

**Test material:**

| File | Contents |
|---|---|
| `tests/v12/` | 84 frames written in the six modes of 0.0.1 (top level), 274 frames written by 0.0.2 (`r0.0.2/`) and codec folders `codecs/<name>/` (frames of a new codec frozen before the release that ships it: `codecs/kmp3/`, 3 kmp3 frames, section 25.7; `codecs/kjpg/`, 10 kjpg frames, section 26.13; `codecs/kcol/`, 4 columnar frames, section 27.5), each with its original. `r*/frames.json` and `codecs/*/frames.json` give each frame's options and SHA-256, the original's SHA-256 and a summary of its blocks; `MANIFEST` and `codecs/*/MANIFEST` list the frame and original pairs |
| `tests/khash64_vectors.txt` | the khash64 vectors |
| `tests/format_reference.py` | the container layer in Python, checked against both of the above |
| `tests/coder_reference.py` | the coders and transforms of sections 14 to 21 in Python, decoding every corpus block and leaf that uses them |
| `tests/bwt_reference.py`, `tests/kimg_reference.py`, `tests/cm_reference.py`, `tests/kjpg_reference.py` | the coders of sections 22, 23, 24 and 26 in Python; `tests/vectors/` holds encoder-written streams for variants the corpus lacks |
| `tests/kcol_reference.py` | the columnar layout and its Snappy compressor (section 27) in Python, rebuilding every codec-57 frame of the corpus from its layout |

## 13. What is not yet written out

Every payload that section 13 used to list now has its own section:
- sections 14 to 18: KLZH2 (32) with krans, KLZ (28), KLZH (29) and khuf (27);
- section 19: the byte-plane shuffle (plan 2, tflag 1) and x86 filter (plan 7, tflag 8) inverses;
- section 20: every transform inverse except the ARM64 filter (SPEC.md) and the shuffle and x86 filter (section 19):
  tflags 1-7, 9, 10, 12 and 13;
- section 21: KLZMA (24);
- section 22: the BWT stream (18): LZP, inverse BWT and QLFC with libbsc's tables as normative data;
- section 23: kimg (31);
- section 24: context mixing: CM (7), CMI (17) and CMP (25), with the mixer priors as normative data;
- section 26: kjpg (52), with its priming header as normative data.

The other ids of the registry (section 8.1) are specified in SPEC.md, as their rows say. Where SPEC.md leaves a detail
open, the reference implementation at tag `v0.0.2` decides it, and a change to such a decoder that changes the decoded
bytes of any version-12 frame is a format change (COMPATIBILITY.md), whether or not the corpus catches it.

## 14. Native coders: common rules

Sections 14 to 18 specify Kolmo's own coders: khuf (27), krans (inside 32), KLZ (28), KLZH (29) and KLZH2 (32). A
coder is called with a byte string `in` (its *stream*) and the number `n` of bytes it must produce. For a block, the
stream is the payload after the plan and the meta (§6.1), and `n` is the transformed length, or `raw` when there is no
transform. For a graph leaf, the stream is the leaf's coded bytes and `n` its raw length (SPEC.md, *Kolmo graph
blocks*). A coder either produces exactly `n` bytes or refuses the stream as corrupt. It never reads outside `in`.

`tests/coder_reference.py` is an independent Python decoder written from sections 14 to 18. It decodes every block
and graph leaf of the frozen corpus that uses these coders (§18.4).

### 14.1 Varints

- **uv64** is unsigned LEB128: bytes are read in order, byte `k` (from 0) contributes `(byte & 127) << 7k`, and the
  first byte below 128 ends the varint. At most 10 bytes are read. The value is taken modulo 2^64, so the tenth byte
  contributes only its lowest bit.
  - Refuse when the stream ends inside the varint.
  - Refuse when the tenth byte still has bit 7 set.
- **uv32** is the same with at most 5 bytes and the value taken modulo 2^32.
- Overlong encodings, such as `0x80 0x00` for 0, are valid and decode to their value. Encoders write the shortest form.

### 14.2 Match copy

A match `(offset, length)` appends `length` bytes to the output. Each one is the byte `offset` positions before the
output's current end, read after the previous byte of the same match was appended. Matches may overlap their own
output: offset 1 repeats the last byte `length` times.

- Refuse an offset of 0, or an offset larger than the number of bytes already produced by this coder call.
- Refuse a length that would take the output past `n`.
- The window is the coder call's own output. Nothing from earlier blocks or leaves is visible.

## 15. khuf (codec 27): Huffman chunks

Codec 27 is a sequence of **chunks**. Each chunk is decoded in turn and appended to the output, until the output has
`n` bytes:

```
chunk := mode u8 | m uv64 | body
  mode 0 (stored): m bytes
  mode 1 (run):    one byte, repeated m times
  mode 2 (coded):  z uv64 | a khuf block of z bytes, which decodes to m bytes (15.1)
```

Refuse when:
- `mode` > 2;
- `m` is 0, larger than 131072 (128 KiB), or larger than the bytes still missing from the output;
- a stored body, run byte or coded block reaches past the end of the stream (`z` larger than what is left);
- the khuf block is refused;
- bytes are left in the stream after the output reaches `n` bytes. With `n = 0` the stream must therefore be empty.

The encoder writes chunks of 128 KiB except the last one. Inside KLZH2 it also cuts them at other points (§18.3), so
a decoder must accept any `m` within the rules above.

### 15.1 khuf block

A khuf block codes `m` bytes, 2 ≤ m ≤ 131072, with a canonical prefix code of at most 11 bits per symbol, in four
interleaved bit streams:

```
block := table | L0 uv64 | L1 uv64 | L2 uv64 | stream 0 (L0 bytes) | stream 1 (L1) | stream 2 (L2) | stream 3 (the rest)
```

Refuse `m` < 2 or `m` > 131072.

**Table.** The first byte is `k`; the code has `c = k + 1` symbols.
- **Sparse** (`k` < 48): `c` pairs `symbol u8, length u8` follow, in any order. Refuse when:
  - the pairs reach past the end;
  - a symbol appears twice;
  - a length is 0 or above 11;
  - `c` = 1.
- **Dense** (`k` ≥ 48): a byte `last` follows, then `⌊(last + 2) / 2⌋` bytes of 4-bit lengths for symbols 0 to
  `last`, two per byte, the even symbol in the low nibble. When `last` is even, the high nibble of the final byte is
  ignored. Symbols above `last` have length 0, and length 0 means absent. Refuse when:
  - the bytes reach past the end;
  - a length is above 11;
  - the number of non-zero lengths is not `c`.
- In both forms, refuse unless the code is complete: the sum of `2^(11 − length)` over present symbols must be exactly
  `2^11`.

**Canonical codes.** Assign codes as in DEFLATE (RFC 1951, 3.2.2):
1. Order the present symbols by length, then by symbol value.
2. Number them with consecutive integers. Before each increase in length, shift the counter left by one bit for every
   length step.

Formally, with `count[l]` the number of symbols of length `l`:
- `next[1] = 0`;
- `next[l] = (next[l−1] + count[l−1]) << 1`;
- each symbol, in increasing symbol order, takes `next[length]++`.

**Bit order.** Each stream is read as a sequence of bits: byte 0 first and, within a byte, the least significant bit
first. A code is matched most significant bit first: the first bit read is the top bit of the `length`-bit code.

**Streams.** Let `seg = ⌈m / 4⌉`. Stream `q` (0-3) decodes output bytes `[min(m, q·seg), min(m, (q+1)·seg))`. A stream
may therefore code no symbols. Read the three lengths as uv64, then refuse when:
- one of them is larger than the block;
- `L0 + L1 + L2` is larger than what follows them.

`L3` is the rest of the block. Then refuse when any `Lq` is greater than `⌊seg · 11 / 8⌋ + 2`.

To decode stream `q`, decode its symbols one by one from its bits. A code may need bits past the stream's end. Those
bits never change a decoded symbol, because the code is complete, but they do count as consumed. Let `b` be the bits
the stream's symbols take in total. Refuse when:
- `b` > `8 · Lq`;
- `Lq` > 0 and `b` ≤ `8 · (Lq − 1)`, so a whole byte is unused;
- `Lq` = 0 and `b` > 0.

Bits after the last symbol in the stream's final byte are ignored.

## 16. krans: static order-0 rANS

krans codes `n` ≥ 1 symbols (bytes) with eight interleaved rANS states, 12-bit probabilities and 16-bit
renormalisation. It appears only inside KLZH2 (§18.3).

```
krans := top u8 | f[0] uv32 … f[top] uv32 | x[0] u32 … x[7] u32 | W0 uv32 … W6 uv32 | word stream 0 … word stream 7
```

**Frequencies.** `top` is the largest symbol that can appear. Each `f[s]` is the frequency of symbol `s`, where 0
means absent; `f[top]` may be 0. Refuse when:
- `n` = 0, or the stream is shorter than 2 bytes;
- an `f[s]` is above 4096;
- the frequencies do not sum to exactly 4096.

`start[s]` is the sum of `f[t]` for `t < s`, and slot `j` (0-4095) belongs to the symbol `s` with
`start[s] ≤ j < start[s] + f[s]`.

**One symbol.** If exactly one frequency is non-zero (it is then 4096), the stream must end right after the frequency
list, and the output is that symbol `n` times. Refuse any further byte.

**States and word streams.** Otherwise:
1. Eight little-endian `u32` initial states follow. Refuse when fewer than 32 bytes are left, or when a state is
   below 2^16.
2. Seven uv32 byte lengths `W0`-`W6` follow. Word stream `k` (0-6) is the next `Wk` bytes, and word stream 7 is the
   rest of the payload. Refuse when a `Wk` is larger than what is left.

**Decoding.** Output symbol `j` (0 to n−1) uses state `k = j mod 8`:

```
slot = x[k] mod 4096
s    = the symbol of slot                      → output byte j
x[k] = f[s] · (x[k] >> 12) + slot − start[s]
if x[k] < 2^16:                                → read one word
    refuse if fewer than 2 bytes are left in word stream k
    x[k] = (x[k] << 16) | (first byte << 8) | second byte     (the word is big-endian)
```

At most one word is read per symbol, and all arithmetic fits in 32 bits.

**End.** After `n` symbols, refuse unless:
- every state equals 2^16;
- every word stream is used up exactly.

## 17. KLZ (codec 28): byte-aligned LZ77

A KLZ stream is a sequence of *sequences*. Each one holds some literals and then, except in the last sequence, one
match:

```
sequence := token u8 | literal-length extension | literals | offset (2 or 3 bytes) | match-length extension
token    := bits 0-2: literal length (7: extended) | bits 3-6: match length − 4 (15: extended) | bit 7: wide offset
```

1. **Literal length.** `ll = token & 7`. If it is 7, read extension bytes and add each one to `ll`, stopping after the
   first byte that is not 255.
2. **Literals.** Copy the next `ll` bytes of the stream to the output. Refuse when the stream has fewer than `ll`
   bytes left, or when the output would pass `n`.
3. **End.** If the output now has exactly `n` bytes, the stream ends here. Refuse unless:
   - bits 3-7 of the token are 0;
   - no byte of the stream is left.
4. **Offset.** Otherwise the offset is a little-endian integer of 3 bytes when bit 7 is set, else 2 bytes. Refuse
   when the bytes run out. A 3-byte offset below 65536 is valid.
5. **Match length.** `ml = (token >> 3) & 15`. If it is 15, add extension bytes as in step 1. Then `ml += 4`.
6. **Match.** Copy the match (§14.2), then continue with the next sequence. Refuse when there is no byte left for the
   next token.

The output can only end in step 3, so the last sequence of a stream is one whose literals complete the output. When a
match completes the output, a last sequence with no literals follows: the single token `0x00`. When `n` = 0 the
stream is that token alone.

## 18. KLZH (codec 29) and KLZH2 (codec 32): LZ77 with entropy-coded streams

KLZH2 is written at levels 2 to 7 and in graph leaves. KLZH is read only, with three differences (§18.5).

### 18.1 Layout

```
klzh2 := ns uv64 | nl uv64 | stream(literals, nl) | stream(ll codes, ns) | stream(ml codes, ns) | stream(offset codes, ns) | extra bits
stream(·, count) := mode u8 | z uv64 | z bytes
```

- `ns` is the number of sequences and `nl` the number of literal bytes. Refuse when `ns` > `⌊n / 3⌋ + 1` or `nl` > `n`.
- Each of the four streams decodes to `count` bytes:
  - **mode 0:** khuf chunks (§15) of `count` bytes;
  - **mode 1:** krans (§16) of `count` symbols. Only the three code streams may use it.
- Refuse when:
  - the mode byte is missing or above 1, or is 1 for the literal stream;
  - `z` is larger than what is left;
  - the stream's coder refuses its `z` bytes;
  - `count` is 0 and `z` is not 0. A stream of `count` 0 is `mode, 0`: its coder is not called, and any mode byte 0 or
    1 is accepted.
- The **extra bits** are the rest of the payload. They are read as one bit sequence: byte 0 first, least significant
  bit first. A value of `k` extra bits is the next `k` bits, the first one being bit 0 of the value.

### 18.2 Codes

All code streams are checked before any sequence is decoded. Refuse when:
- any literal-length or match-length code is 72 or more;
- any offset code is above 32.

**Length codes** (literal lengths, and match length − 3). Code `c` gives a base and a count of extra bits:

| c | base | extra bits |
|---|---|---|
| 0-15 | c | 0 |
| 16-71 | `2^h + (c mod 2) · 2^(h−1)`, with `h = 4 + ⌊(c − 16) / 2⌋` | h − 1 |

The value is the base plus the extra bits. Code 16 covers 16-23, code 17 covers 24-31, code 18 covers 32-47, and so
on. Code 71 covers `3·2^30` to `2^32 − 1`.

**Offset codes.** The decoder keeps three recent offsets `r0, r1, r2`, which start as `1, 4, 8` for each coder call.

| code | offset | recent offsets afterwards |
|---|---|---|
| 0 | r0 | unchanged |
| 1 | r1 | r1, r0, r2 |
| 2 | r2 | r2, r0, r1 |
| 3 + h (h = 0 to 29) | `2^h` + h extra bits | new, r0, r1 |

### 18.3 Decoding

For each sequence `k` = 0 to ns−1, take code `k` of each code stream and do the following:

1. **Literal length.** `ll` = value of the literal-length code. Read its extra bits.
2. **Match length.** `ml` = value of the match-length code, plus 3. Read its extra bits. **In 0.0.2 this sum is taken
   modulo 2^32.** For code 71 with extra bits of at least `2^30 − 3`, `ml` therefore becomes 0, 1 or 2. A decoder must
   reproduce this. No encoder writes such a sequence, and a later version of this document may forbid it.
3. **Offset.** Get the offset from the offset code, reading its extra bits when the code is 3 or more.
4. **Literals.** Copy the next `ll` bytes of the literal stream to the output. Refuse when fewer than `ll` literals
   are left, or when the output would pass `n`.
5. **Match.** Copy the match `(offset, ml)` (§14.2). A match of length 0 copies nothing, but its offset is still
   checked.

After the last sequence:
- Refuse unless the literals left equal the output bytes still missing. Then copy them.
- Refuse when the extra bits used reach past the end of the payload. Let `b` be the extra bits consumed by all the
  sequences: refuse when `⌈b / 8⌉` is greater than the length of the extra-bit area. Bits past the end were read as
  zeros, but such a stream is refused anyway.
- Bytes after the last extra bit are ignored. The encoder writes none.

The encoder cuts the khuf chunks of each stream where the input crosses a multiple of 64, 128, 256 or 512 KiB. This
is an encoder choice; §15 decodes any chunk sizes.

### 18.4 Test coverage

The corpus (`tests/v12`, both releases) has the following material for these coders, all of which
`tests/coder_reference.py` decodes:
- 132 KLZH2 blocks and 29 KLZ blocks:
  - 74 KLZH2 and 22 KLZ blocks have no transform and are compared with the original;
  - 35 KLZH2 blocks are under a transform of section 20 and are compared with the original after its inverse;
  - 23 KLZH2 and 7 KLZ blocks have an inverse in section 19 or SPEC.md and are checked through the block checksum
    after it: 20 + 7 under the byte-plane shuffle, 2 under the ARM64 filter, 1 under the x86 filter;
- 17 KLZH2 graph leaves and 47 khuf graph leaves, checked to decode to their raw length;
- more than 40 krans streams inside them.

The test also checks that one stream for each of several refusal rules above is refused. The decoders were also
compared with the 0.0.2 C decoders on about 26,000 mutated corpus streams. Both refused the same streams and decoded
the others to the same bytes. No frame uses KLZH (29).

### 18.5 KLZH (codec 29, read only)

KLZH is KLZH2 with these differences:
- there is no mode byte: each stream is `z uv64 | khuf chunks`;
- `ns` ≤ `⌊n / 4⌋ + 1`;
- the match length is the code's value plus **4**;
- offset codes go up to 26, so offsets are below 2^24. Refuse an offset code above 26.

## 19. Simple inverse transforms

### 19.1 Byte-plane shuffle (plan type 2, tflag 1)

The plan is `2, w, c, d`, where `w` is the element width (2, 4 or 8), `c` the number of channels (1-8) and `d` the
delta flag. Refuse other `w` or `c`. The coded stream decodes to `raw` bytes. Let `u = w · c` and `rows = ⌊raw / u⌋`.
The first `rows · u` decoded bytes are `w · c` planes of `rows` bytes each. Plane `b · c + ch` holds byte `b` (from the
least significant) of channel `ch`'s values, in row order. For each channel, the value of row `r` is the
little-endian `w`-byte integer gathered from its planes:
- when `d` = 0, this is the value itself;
- otherwise it is the difference from the previous row's value of that channel, modulo `2^(8w)` (the value before row 0
  is 0), and the value is the running sum.

Value `(r, ch)` is written little-endian at offset `(r · c + ch) · w`. The last `raw − rows · u` decoded bytes are
copied unchanged.

### 19.2 ARM64 branch filter (plan type 11, tflag 14)

Specified in SPEC.md, *ARM64 branch filter*. `tests/coder_reference.py` implements it from that text.

### 19.3 x86 call/jump filter (plan type 7, tflag 8)

Encoders write the plan as `7, 0, 0, 0`. A decoder ignores `a`, `b` and `c`: the 0.0.1 and 0.0.2 planners could
leave there the parameters of a byte-plane shuffle plan that lost its trial (`src/plan/planner.c`, fixed in the
Unreleased encoder), so refusing them could refuse frames those releases wrote. A later x86 filter therefore needs
a new plan type, not new values of plan 7's parameters. There is no meta, and the coded stream decodes to `raw` bytes, which the inverse changes in
place. For each position `i` from 0 to `raw − 5`, in increasing order, look at the block's bytes as they are at that
moment, including changes made at earlier positions. If both of these hold:
- `b[i]` is `0xE8` or `0xE9`;
- `b[i+4]` is `0x00` or `0xFF`;

then replace the 24-bit little-endian value in `b[i+1..i+3]` by that value minus `i`, modulo 2^24. Then continue at
`i + 1`, not after the four bytes. A block shorter than 5 bytes is unchanged. `i` is the offset in the block, not in the
file.

The encoder applies the same rule with `+ i`, from the last position to the first.

## 20. Text transforms

These inverses take the coder's output `t` (the *transformed bytes*, of the transformed length in the block's meta,
§6.1) and produce the block's `raw` bytes, called `n` here. Each one either produces exactly `n` bytes or refuses
the block as corrupt. `u32` fields are little-endian.

### 20.1 Line classes (plan type 10, tflag 12)

Fixed-width lines stored column by column.

```
t := 1 u8 | K u8 | L u32 | tail u32 | other u32 | K × (len u32, count u32) | class u8 × L | other lines | tail | columns
```

- `L` is the number of lines and `K` (1-8) the number of classes. Class `k` (1-based) holds `count` lines of `len`
  bytes, not counting their newline.
- `class` gives each line in order its class: 0 for an *other* line, else 1 to K.
- *Other lines* is `other` bytes: the other lines in order, each with its newline.
- *Tail* is the `tail` bytes after the last newline of the block.
- *Columns* holds the classes in order 1 to K. Class `k` is `len` columns of `count` bytes: column `j` holds byte `j`
  of each of the class's lines, in line order.

Let `covered = Σ len·count` and `lines = Σ count`, computed exactly. Refuse when:
- `t` is shorter than 14 bytes, or its first byte is not 1;
- K is 0 or above 8, or `t` is shorter than `14 + 8K`;
- a `len` is 0 or above 4096;
- `L > n` or `lines > L`;
- `14 + 8K + L + other + tail + covered ≠ |t|`, or `covered + lines + other + tail ≠ n`.

Decode the lines in order:
- A class-`k` line is `len` bytes from the class's columns, then a newline.
- An *other* line is the next bytes of the other-lines area, up to and including the next newline.

Refuse when:
- a class id is above K;
- a class has more lines than its `count`, or fewer at the end;
- no newline is left in the other-lines area;
- the output would pass `n`;
- the other-lines area is not used up exactly;
- the bytes left to produce are not exactly `tail`.

Then append the tail. Class column bytes are copied as they are and are not checked, so they may hold newlines.

### 20.2 Word dictionary (plan type 8, tflag 9)

Frequent words are replaced by two-byte codes whose first byte is a *prefix* byte.

```
t := np u8 | prefix u8 × np | cap u8 | nw u32 | word × nw | text
word := 3 to 48 bytes | '\n'
```

Refuse when:
- `t` is shorter than 6 bytes;
- `np` is 0 or above 64, or `t` is shorter than `np + 6`;
- two prefixes are equal, or `cap` equals a prefix;
- `nw > 256·np` or `nw > 16384`;
- a word is missing its newline, or is shorter than 3 or longer than 48 bytes. A word may hold any byte except
  newline.

The **text** is the rest of `t`. Read it from the start:
- A byte that is neither a prefix nor `cap` is copied to the output.
- A prefix byte `P` and the next byte `x` are the code `256·index(P) + x`, where `index(P)` is P's position in the
  prefix list (0-based). They are replaced by word number `code`.
- `cap` must be followed by a prefix byte. The code after it is replaced by its word with bit 5 of the word's first
  byte cleared (`& 0xDF`).

Refuse when:
- `cap` is not followed by a prefix byte;
- a prefix byte is the last byte of the text;
- `code ≥ nw`;
- the output would pass `n`, or ends shorter than `n`.

### 20.3 Log templates (plan type 4, tflag 5)

Lines that share a *template* are stored once as the template plus one column per variable token.

```
t := 1 u8 | L u32 | T u32 | tail u32 | dict u32 | rare u32 | ids | dict bytes | rare bytes | tail bytes | columns
```

**Integer arrays.** An integer array of `m` values is `mode u8 | w u8 | w planes of m bytes`.
- Plane `b` holds byte `b` (from the least significant) of each value's unsigned `w`-byte code `z`.
- The value is `zigzag⁻¹(z) = (z >> 1) XOR −(z & 1)`.
- With `mode` 1, values are deltas: each value is the running sum of the decoded deltas, modulo 2^64, starting from 0.
- Refuse `mode > 1`, `w` = 0 or above 8, or fewer than `m·w` bytes left.
- Values are then read as unsigned 64-bit numbers.

**Header and ids.** Refuse when:
- `t` is shorter than 21 bytes, or its first byte is not 1;
- `L > n`, `T > L` or `tail > n`.

`ids` is an integer array of `L` values, the template id of each line. Refuse an id above T, where 0 means a
*rare* line. Then `dict`, `rare` and `tail` bytes follow; refuse when they do not fit. `m_t` is the number of lines with
id `t`.

**Templates.** The dictionary holds templates 1 to T, each ending in a newline.
- Byte `0x01` in a template is a placeholder.
- A template with `p` placeholders is `p + 1` literal pieces separated by them.
- Placeholders are numbered as *columns* in order: template 1's first, and so on.
- Refuse when a template has no newline, or bytes are left after template T.

**Columns.** The total number of columns times 5 must not exceed the bytes left; refuse otherwise. Then each column of
template `t` follows, in column order, and has `m_t` values:
- **Type 0, text:** `size u32 | size bytes`. The values in order, each ending in a newline.
- **Type 1, skeleton:** `g u8 (1-12) | g + 1 pieces (len u8 | len bytes) | g runs`, where a run is
  `pad u8 (0-18) | integer array of m_t values`. Every value of a run must be below `10^pad` when `1 ≤ pad ≤ 17`,
  and below `10^18` when `pad` is 0 or 18.
- Any other type, a value outside those ranges, or bytes left after the last column are refused.

**Output.** For each line, in order:
- **Id 0:** copy the next line of the rare area, up to and including its newline. Refuse when the rare area has no
  newline left.
- **Id `t`:** write the template's pieces. In place of each placeholder, write the next value of its column:
  - for a **text** column, the bytes up to the next newline of its area, without the newline. Refuse when there is
    none.
  - for a **skeleton** column, piece 0, run 0's value, piece 1, … , run `g−1`'s value, piece `g`. A run value is
    written in decimal. When `pad` > 0 it is left-padded with `0` to `pad` digits.

  Then write a newline.

Refuse when:
- the output would pass `n`;
- the rare area is not used up;
- a text column's area is not used up;
- the bytes left to produce are not exactly `tail`.

Then append the tail.

### 20.4 Minified JSON (plan type 4, tflag 10)

The meta is 8 bytes: the transformed length, then `k u32`, the number of newlines the encoder inserted. Refuse
`k > n`. The transformed bytes decode by §20.3 to `n + k` bytes, not `n`. Remove every newline from them, and refuse
unless exactly `n` bytes remain. The encoder uses this only on blocks without newlines.

### 20.5 Table (plan type 3, tflag 4)

A delimited table stored column by column, with typed numeric columns. The plan is `3, delim, …`. Only `a`, the
delimiter byte, is used by the decoder. Integers are little-endian. `zigzag⁻¹` is as in §20.3, and "wrapping"
arithmetic is modulo 2^64 on signed 64-bit values.

```
t := k u32 | nr u32 | nexc u32 | noNL u32 | gcol i32 | nform u32 | formula × nform | exception × nexc | column × k
formula   := y u16 | a u16 | b u16 | form u8 | 1 byte (ignored) | factor f64      (16 bytes)
exception := row u32 | fields u32                                                 (8 bytes)
column    := type u8 | size u32 | body (size bytes)
```

**Header.**
- `k` is the number of columns and `nr` the number of rows.
- `noNL` non-zero means the last row has no newline.
- `gcol` is the group column, or −1 for none.
- Refuse when:
  - `t` is shorter than 24 bytes;
  - `k` is 0 or above 256, `nform > 256`, or `gcol` is below −1 or not below `k`;
  - the formulas and exceptions do not fit in `t`;
  - `nr > n + 1`.
- A formula's `form` is 1 (ratio), 2 (difference) or 3 (percent change); refuse any other value. Refuse `y ≥ k` or
  `a ≥ k`, and for a ratio `b ≥ k`. `factor` is an IEEE 754 double.

**Exceptions** mark short rows. Row `row` has only `fields` fields, the first ones. Refuse when:
- `fields` is 0 or above `k`;
- `row ≥ nr`;
- rows are not strictly increasing.

Column `j` therefore has `nr` minus the number of exceptions with `fields ≤ j` entries. Refuse a column whose count
differs.

**Columns.** Refuse a `type` other than 0 or 2, or a `size` larger than what is left. Bytes left at the end of a body
are ignored.
- **Text (type 0):** `cnt u32 | nlong u32 | lens u8 × cnt | long u32 × nlong | data`.
  - A length byte of 255 takes the next `long` value instead.
  - The values are consecutive slices of `data`.
  - Refuse when the body is shorter than 8 bytes, or `cnt` or `nlong` exceeds the body size.
  - Refuse when the arrays do not fit, the number of 255 bytes is not `nlong`, or the lengths add up to more than
    `data`.
- **Numeric (type 2):** `cnt u32 | nnum u32 | nx u32 | S u8 | w u8 | mode u8 | fid u8 | kind u8 × cnt | sd u8 × nnum | planes | xlen u32 × nx | xdata`.
  - `kind` gives each entry: 0 empty, 1 a number, 2 a text exception.
  - `S` is the column's scale: values are integers in units of `10^−S`.
  - `sd[i]` is how many trailing digits number `i` drops when it is printed.
  - `planes` is `w` byte planes of `nnum` bytes each. Plane `b` holds byte `b` of each number's code `z`, and the
    residual is `zigzag⁻¹(z)`.
  - Text exceptions are consecutive slices of `xdata`, with lengths from `xlen`.
  - Refuse when:
    - the body is shorter than 16 bytes;
    - `S > 18`, `w` is 0 or above 8, `mode > 5`, `cnt` exceeds the body size, or `nnum` or `nx` exceeds `cnt`;
    - the arrays do not fit;
    - a kind is above 2, or the counts of kinds 1 and 2 are not `nnum` and `nx`;
    - an `sd` is above `S`;
    - the `xlen` add up to more than `xdata`.

The table is **aligned** when `nexc` is 0 and every column has `nr` entries.

**Group ids.** With `gcol ≥ 0`, refuse unless column `gcol` is text and the table is aligned. Row 0 has group 0, and
each later row has the previous row's group, plus 1 when its `gcol` value differs from the previous row's. Without a
group column every row is in group 0.

**Numbers.** Modes 2-5 need an aligned table; refuse them otherwise. Decode the columns of modes 0, 1, 2, 4 and 5
first, then those of mode 3. For the `i`-th number of a column (in row order), let `r` be its residual. "Same group"
means `i > 0` and its row is in the same group as the previous number's row.
- **Mode 0:** `v = r`.
- **Mode 1:** `v` = the running sum of the residuals, wrapping.
- **Mode 2:** `v = previous v + r` in the same group, else `r`.
- **Mode 4:** in the same group, `d = r + previous d` (just `r` for the group's second number), and `v = previous v + d`.
  Otherwise `v = r`.
- **Mode 5:** in the same group, for the group's second number `d = r`. After that, `dd = r + previous dd` (just `r` for
  the group's third number) and `d = dd + previous d`. Then `v = previous v + d`. Otherwise `v = r`.
- **Mode 3 (formula):**
  1. **Checks.** Refuse when `fid ≥ nform`, or formula `fid`'s `y` is not this column. Refuse when its source column
     `a` (and `b` for a ratio) is not numeric or is itself of mode 3.
  2. **Source values.** A source column gives each row the double `exact(v, sd) / 10^(S − sd)`, or NaN for a row
     without a number.
     - `exact(v, s)` is `(v >> s) · inv(5^s) mod 2^64`, read as signed. `>>` is an arithmetic shift, and `inv(5^s)` is
       the inverse of `5^s` modulo 2^64. It equals `v / 10^s` when `10^s` divides `v`.
     - `10^x` is the exactly representable double.
  3. **Prediction**, with doubles in IEEE 754 round-to-nearest, evaluated left to right with no fused multiply-add.
     Division by zero gives ±infinity or NaN, as IEEE 754 defines. For row `t`:
     - ratio: `A[t] / B[t] · factor`;
     - difference: `(A[t] − L) · factor`;
     - percent: `(A[t] − L) / L · 100 · factor`.

     `L` is `A[t−1]` when row `t − 1` exists and is in the same group, else NaN.
  4. **Value.** Let `p = prediction · 10^S`. If `|p| < 2^62`, which excludes NaN and infinities,
     `v = r + roundeven(p)`. Otherwise `v = r`.

**Printing a number.**
1. Write `v` as a fixed-point decimal with exactly `S` digits after the point and at least one before it, with `-`
   for negative values. When `S` is 0 there is no point.
2. Drop its last `sd` characters, plus the point when `sd = S > 0`. The dropped digits are not checked.

**Rows.** For row 0 to `nr − 1`:
- write its fields, `k` of them or `fields` for an exception row;
- separate the fields by the delimiter;
- end the row with a newline, except the last row when `noNL` is non-zero.

A field is:
- for a text column, its next value;
- for a numeric column, nothing (kind 0), the next printed number (kind 1) or the next text exception (kind 2).

Refuse when the output would pass `n`, or ends shorter.

**Fields over 65535 bytes.** A conforming decoder must decode a table whose text values or text exceptions are longer
than 65535 bytes. The 0.0.2 encoder writes such blocks: any CSV whose rows all have the same field count, with one
field longer than 64 KiB, at levels 3-9. The 0.0.2 decoder refused them in aligned tables, so 0.0.2 could not read
those files. Its fast path kept field lengths in 16 bits and never fell back to the row path. Releases after 0.0.2
decode them by the rules above, to the original. `tests/v12/r0.0.2/longfield.csv.*` are two such frames written by
0.0.2.

Table v1 (tflag 3) is in §20.9 and the column-split table (tflag 13) in §20.10.

### 20.6 Typed transpose (plan type 1, tflags 1 and 2)

Delimited text stored field column by field column. The plan is `1, delim, quotes, c`, with `k = c + 1` columns.
- The meta is `k` sizes, `u32` each.
- The coded stream decodes to `raw` bytes: column 0's bytes, then column 1's, and so on, each of its size.
- Refuse when the sizes do not add up to exactly `raw`.

A byte is a **terminator** when it is a newline or `delim`. With tflag 1 and `quotes` non-zero, `"`, `[` and `]` are
terminators too. With tflag 2 the quote rule is off whatever `quotes` holds.

Rebuild the text with a current column `j` (starting at 0) and the flags `inq` and `inbr` (starting clear). Until the
output has `raw` bytes:
1. Copy bytes from column `j`'s next unread position up to and including its next terminator, or to the end of the
   column when it has none left. Refuse when this copies nothing or would pass `raw`.
2. If the last byte copied is a terminator:
   - with quotes on, `"` toggles `inq` when `inbr` is clear; `[` sets `inbr` when `inq` is clear; `]` clears `inbr`
     when `inq` is clear;
   - a newline sets `j = 0` and clears both flags;
   - `delim` with both flags clear moves to the next column, `j = j + 1`, unless `j` is already `k − 1`.

### 20.7 16-bit image (plan type 5, tflag 6)

```
t := be u8 | skip u8 | mode u8 | 1 byte (ignored) | W u32 | N u32 | skip bytes | lo × N | hi × N | tail
```

**Header.** Refuse when:
- `t` is shorter than 12 bytes;
- `be > 1`, `skip > 1` or `mode > 2`;
- `W` is 0 or above 4096;
- `skip + 2N > raw`;
- `|t|` is not exactly `12 + skip + 2N + tail`, where `tail = raw − skip − 2N`.

**Samples.** Sample `i` (0 to N−1) is predicted from the samples already decoded. Let `L = x[i−1]`, `U = x[i−W]` and
`UL = x[i−W−1]`, each 0 when its index is negative. The prediction is:
- mode 0: `L`;
- mode 1: `⌊(L + U) / 2⌋`;
- mode 2: `min(L, U)` if `UL ≥ max(L, U)`; `max(L, U)` if `UL ≤ min(L, U)`; otherwise `L + U − UL`.

The residual is `zigzag⁻¹(lo[i] + 256·hi[i])` (§20.3) and `x[i] = (prediction + residual) mod 2^16`.

**Output.** The `skip` bytes, then the N samples, each written as 2 bytes (big-endian when `be` is 1, else
little-endian), then the tail.

### 20.8 Fixed-size records (plan type 6, tflag 7)

```
t := P u16 | nf u8 | 1 byte (ignored) | nrec u32 | pre u32 | tail u32 | field × nf | pre bytes | tail bytes | bodies
field := o u8 | w u8 | kind u8 | 1 byte (ignored) | size u32
```

The block is `pre` bytes, `nrec` records of `P` bytes, then `tail` bytes. Each field covers bytes `o .. o + w − 1` of
every record, and its body (`size` bytes, in field order) holds those bytes for all records. Field values are
little-endian unsigned `w`-byte integers.

**Header.** Refuse when:
- `t` is shorter than 16 bytes;
- `P` is below 2 or above 64, or `nf` is 0 or above 64;
- `pre > raw`, `tail > raw`, or `nrec·P + pre + tail ≠ raw`;
- `16 + 8·nf + pre + tail > |t|`.

**Fields.** Refuse when:
- `w` is not 1, 2, 4 or 8;
- `o + w > P`;
- `size` is larger than what is left;
- a record byte is covered by two fields, or any byte `0 .. P−1` is covered by none;
- bytes are left after the last body.

**Bodies.** *Planes* of `m` values of `w` bytes are `w` arrays of `m` bytes, array `b` holding byte `b` of each value.
- **kind 0, raw:** planes of the `nrec` values. Refuse unless `size = nrec·w`.
- **kind 1, delta:** the same, then each value is the running sum modulo `2^(8w)`.
- **kind 2, dictionary:** `count u32 | iw u8 | planes of count values (w bytes) | planes of nrec indices (iw bytes)`.
  - The dictionary values are running sums modulo `2^(8w)` of the stored ones.
  - Each record's value is the dictionary entry at its index.
  - Refuse when `iw` is not 1, 2 or 4, `count` is 0, `size ≠ 5 + count·w + nrec·iw`, or an index is `≥ count`.
- **kind 3, quantised doubles** (only with `w = 8`): `c f64 | delta u8 | pfor (nrec values) | pfor (nrec values)`.
  - A **pfor** is `pw u8 (1-8) | ne u32 | planes of nrec values (pw bytes) | ne × (index u32, value u64)`. Each pair
    replaces value `index`. Refuse a `pw` outside 1-8, an `index ≥ nrec`, or a pfor that does not fit.
  - The first pfor holds zigzag codes of integers `q`. With `delta` 1, `q` is their running sum, wrapping modulo 2^64.
  - The second pfor holds zigzag codes of corrections `e`, and must end exactly at the end of the body.
  - The value is the bit pattern of the double `q · c`, computed in IEEE 754 round-to-nearest from `q` converted to a
    double, plus `e`, modulo 2^64.
  - Refuse when `size < 19`, `delta > 1`, or `c` is not a finite number above 0.
- Any other kind, or kind 3 with `w ≠ 8`, is refused.

Copy the `pre` bytes to the start and the `tail` bytes to the end of the block. Each field writes its values into its
bytes of each record.

### 20.9 Table v1 (plan type 3, tflag 3)

The table layout of earlier releases. No 0.0.1 or 0.0.2 encoder writes it, but decoders accept it. Its checks are
looser than table v2's, and a decoder must reproduce them exactly. In particular, exception entries that do not match
are skipped, unused numbers are allowed, and bytes after the last column are ignored.

```
t := k u32 | nr u32 | nexc u32 | noNL u32 | exception × nexc | column × k
exception := row u32 | fields u32
column    := type u8 | size u32 | body
```

**Header.** Refuse when:
- `t` is shorter than 16 bytes;
- `k` is 0 or above 256;
- `16 + 8·nexc > |t|`;
- `nr > n + 1`, or `nexc > nr`.

**Columns.** Refuse a `type` above 1, or a body that does not fit. Bytes after the last column are ignored.
- **Type 0, text:** `cnt u32 | nlong u32 | lens u8 × cnt | long u32 × nlong | data`, as in §20.5.
  - Refuse when the body is shorter than 8 bytes, or the arrays do not fit.
  - Refuse when a length byte 255 finds no `long` left, or the lengths add up to more than `data`.
  - Unused `long` values are allowed.
- **Type 1, numeric:** `cnt u32 | nnum u32 | nx u32 | S u8 | w u8 | kind u8 × cnt | sd u8 × nnum | planes | xlen u32 × nx | xdata`.
  - Refuse when the body is shorter than 14 bytes, `S > 18`, `w` is 0 or above 8, or the arrays do not fit.
  - The `nnum` numbers are decoded from the planes as residuals `zigzag⁻¹(z)`. Number `i` is the running sum
    (wrapping) of residuals 0 to `i`. Refuse when any `sd[i] > S`, even for a number that no entry uses.
  - Number `i` is printed as `exact(m, sd[i])` (§20.5) in fixed point with `S − sd[i]` decimals (§20.5, step 1,
    with no characters dropped).
  - The entries in order:
    - kind 0 is empty;
    - kind 1 takes the next number;
    - kind 2 takes the next text exception, with its length from `xlen`.

    Refuse a kind above 2, a kind 1 with no number left, a kind 2 with no `xlen` left, or exception text past the
    body. Unused numbers and exceptions are allowed.

**Rows.** Refuse when `nr` exceeds column 0's entry count.
- Walk the rows 0 to `nr − 1` with an exception cursor `e` starting at 0. Row `r` has `k` fields, unless `e < nexc`
  and exception `e`'s row is `r`: then the row has that exception's `fields` fields, and `e` advances. Refuse a
  `fields` of 0 or above `k`.
- Exceptions that are never matched this way are ignored.
- Each column `j` must have exactly as many entries as there are rows with more than `j` fields; refuse otherwise.

Write the rows as in §20.5. Fields are separated by the delimiter, every row ends with a newline except the last one
when `noNL` is non-zero, and the output must be exactly `n` bytes.

`tests/vectors/table_v1/` holds transforms made by the 0.0.2 sources' table-v1 encoder, with their originals.

### 20.10 Column-split table (plan type 3, tflag 13)

The table-v2 stream of §20.5, cut into a header segment and one segment per column, each coded on its own, so a
reader can decode one column without the others. `kolmo --index` writes it. The payload after the plan prefix is:

```
payload := tn u32 | nseg u16 | entry × nseg | coded segments, in order
entry   := codec u8 | raw u32 | coded u32 | check u32
```

**Directory.** Refuse when:
- the payload is shorter than 6 bytes;
- `tn > raw + 16384`, where `raw` is the block's length;
- `nseg` is below 2 or above 257;
- the directory does not fit;
- an entry's codec is neither 0 (stored) nor the block's codec;
- a stored segment's `coded ≠ raw`;
- a segment's coded bytes run past the payload;
- the running sum of `raw` exceeds `tn`;
- the coded lengths do not add up to exactly the bytes after the directory, or the raw lengths to exactly `tn`.

**Segments.** Decode each segment to its `raw` bytes. Refuse unless `check` equals the low 32 bits of
`khash64(segment, 0x74626c63)`. Concatenate the segments into the stream `t`.

**Split.** Refuse unless `t` splits exactly as follows:
- `tn ≥ 24`, `k = u32 t[0..4)` is 1 to 256, `nform = u32 t[20..24)` is at most 256, and `nexc = u32 t[8..12)` is at
  most `tn`;
- the header (24 bytes, the formulas and the exceptions) fits;
- each of the `k` columns' `type u8 | size u32` prefixes and bodies fits, and the last column ends exactly at `tn`;
- `nseg = k + 1`, segment 0 is the header, and segment `j + 1` is column `j`'s section with its 5-byte prefix.

Then decode `t` by §20.5.

## 21. KLZMA (codec 24)

KLZMA is an LZ77 coder with an adaptive binary range coder, in the family of LZMA. It is **not** bit-compatible with
LZMA: the probability layout of the distance and matched-literal trees, the range decoder's start and its end rule
differ. It decodes as below, with every value an unsigned 32-bit integer unless stated otherwise.

```
klzma := props u8 | range-coded bytes
```

**Properties.** `lc = props mod 9`, `lp = ⌊props / 9⌋ mod 5`, `pb = ⌊props / 45⌋`. Refuse when:
- the stream is shorter than 6 bytes;
- `pb > 4` or `lc + lp > 4`.

### 21.1 Range decoder

- **State.** `range = 0xFFFFFFFF`, and `code` is the five bytes after `props`, shifted in one at a time:
  `code = (code << 8 | byte) mod 2^32`. The first of the five bytes is therefore shifted out and has no effect.
- **Reading bytes.** Reading continues from byte 6 of the stream. A byte past the end reads as 0, but still counts as
  read.
- **Normalisation**, after every decoded bit: if `range < 2^24`, set `range = (range << 8) mod 2^32` and
  `code = (code << 8 | next byte) mod 2^32`. This is done once per bit, not in a loop.
- **Probabilities** are 11-bit, start at 1024 and are kept per context. Decoding a bit with probability cell `p`:
  - let `bound = (range >> 11) · p`;
  - if `code < bound`: the bit is 0, `range = bound` and `p += (2048 − p) >> 5`;
  - otherwise: the bit is 1, `code −= bound`, `range −= bound` and `p −= p >> 5`;
  - then normalise.
- **Direct bit** (no probability): `range >>= 1`. The bit is 1 when `code ≥ range`, and then `code −= range`. Then
  normalise.
- **Bit tree** of `k` bits over cells `c[1 .. 2^k − 1]`: start with `m = 1`, and `k` times decode bit `b` with cell
  `c[m]` and set `m = 2m + b`. The value is `m − 2^k`, most significant bit first.
- **Reverse tree**: the same walk, but bit `i` of the walk (from 0) is bit `i` of the value, least significant bit
  first.

### 21.2 Contexts

- `state` is 0 to 11 and starts at 0. After a literal it becomes 0 if it was below 4, `state − 3` if below 10, and
  `state − 6` otherwise. After a match it becomes 7 if it was below 7, else 10. After a long repeat match it becomes
  8 or 11, and after a short repeat 9 or 11, by the same rule.
- `pos` is the number of bytes produced, and `ps = pos mod 2^pb`.
- Four recent distances `rep0`-`rep3` start at 0. A stored distance `d` means "`d + 1` bytes back".
- Cells, each starting at 1024:
  - `is_match[state][ps]`, `is_rep[state]`, `is_rep0[state]`, `is_rep1[state]`, `is_rep2[state]`,
    `is_rep0_long[state][ps]`;
  - `slot[4]` (6-bit trees);
  - `spec[slot]` for slots 4-13, a separate reverse tree for each slot;
  - `align` (a 4-bit reverse tree);
  - two length coders, one for matches and one for repeat matches. Each has `choice`, `choice2`, `low[ps]` and
    `mid[ps]` (3-bit trees) and `high` (an 8-bit tree);
  - literal coders: `0x300` cells for each of the `2^(lc+lp)` literal contexts.

**Length.** If `choice` gives 0, the value is `low[ps]`'s 3-bit tree. Otherwise, if `choice2` gives 0, it is 8 plus
`mid[ps]`'s tree. Otherwise it is 16 plus `high`'s 8-bit tree. The length is that value plus 2, so 2 to 273.

### 21.3 Decoding

Repeat until `pos = n`. Before each symbol, refuse when more than 4 bytes past the end have been read.

1. **Literal** (`is_match[state][ps]` gives 0). The literal context is `((pos mod 2^lp) << lc) + (prev >> (8 − lc))`,
   where `prev` is the last byte produced (0 at `pos` 0), and its cells are `L[0 .. 0x2FF]`.
   - When `state < 7`, the byte is an 8-bit tree over `L[1 .. 255]`.
   - When `state ≥ 7`, let `mb` be the byte `rep0 + 1` back. For bits 7 down to 0, with `sym` the tree index so far:
     while every bit so far equals `mb`'s bit, decode with cell `L[0x100 + 0x100 · mbit + sym]`, where `mbit` is
     `mb`'s current bit. After the first bit that differs, decode the remaining bits with `L[sym]`.
   - Append the byte and update `state`.
2. **Match** (`is_match` 1, `is_rep[state]` 0).
   - Decode the length with the match length coder.
   - Decode `slot` with the 6-bit tree `slot[min(length − 2, 3)]`.
     - If `slot < 4`, `d = slot`.
     - Otherwise let `nb = ⌊slot / 2⌋ − 1` and `d = (2 + (slot mod 2)) << nb`. For slots 4-13, add the `nb`-bit
       reverse tree `spec[slot]`. For slots 14 and up, add `nb − 4` direct bits (most significant first) shifted left
       by 4, then the 4-bit reverse tree `align`. The sum is taken modulo 2^32.
   - The recent distances become `d, rep0, rep1, rep2`. Set `state` to 7 or 10.
3. **Repeat match** (`is_rep[state]` 1).
   - **rep0** (`is_rep0[state]` 0): if `is_rep0_long[state][ps]` gives 0, this is a **short repeat**. Refuse when
     `rep0 ≥ pos`. Otherwise append the byte `rep0 + 1` back, set `state` to 9 or 11 and go on to the next symbol.
     If it gives 1, the distance is `rep0` and the list is unchanged.
   - **rep1, rep2 or rep3**: `is_rep1[state]` 0 selects rep1. Otherwise `is_rep2[state]` 0 selects rep2, and 1
     selects rep3. The selected distance moves to the front, and the ones before it move down one place.
   - Decode the length with the repeat length coder and set `state` to 8 or 11.
4. **Copy.** For a match or long repeat, refuse when `rep0 ≥ pos` or `length > n − pos`. Then copy `length` bytes
   from `rep0 + 1` back (§14.2).

**End.** Refuse when more than 4 bytes past the end have been read. Unread bytes at the end of the stream are ignored.
The encoder ends with 5 flush bytes.

### 21.4 Test coverage of sections 20 and 21

`tests/coder_reference.py` decodes all of the following:
- **Section 20**, compared with the original: 46 corpus blocks coded by KLZH2 or KLZMA under its transforms. These
  are 6 column-split table, 2 transpose, 1 16-bit image, 1 record, 15 table, 11 log-template, 5 minified-JSON, 4 word and 1 line-class block.
  - The table blocks reach numeric modes 0-5, ratio and difference formulas, a group column, short rows, text
    exceptions, empty fields, long-text lengths, fields over 65535 bytes and dropped trailing digits.
  - No corpus block uses the percent-change formula.
  - Blocks under these transforms coded by CM or BWT are not decoded, because those coders are not written out yet.
- **Table v1** (§20.9): the five vectors of `tests/vectors/table_v1/`, compared with their originals.
- **Section 21**: 15 KLZMA blocks and 8 KLZMA graph leaves.
  - 6 blocks have no transform and 5 are under the table or log transform; all 11 are compared with the original;
  - 4 are checked through the shuffle or x86 inverse and their block checksum.

The decoders of sections 20 and 21 were also compared with the 0.0.2 C decoders on mutated corpus streams: about
6,000 transform streams and 8,700 KLZMA streams. Both refused the same streams and decoded the others to the same
bytes.

## 22. BWT stream (codec 18)

Kolmo's block-sorting coder: optional LZP, the Burrows-Wheeler transform and QLFC entropy coding. The LZP, BWT and
QLFC stages are those of libbsc 3.4.0, and the QLFC models use libbsc's tables and constants. Those are normative data
here, in `tests/format_tables/qlfc.json`:
- `bsc_stretch_table` and `bsc_squash_table`, 4097 entries each;
- `model_rank_state_table` (32768) and `model_run_state_table` (8192);
- the counter and mixer constants. A constant is named `{M|F}_{RANK|RUN}_{XY}_{TH0|AR0|TH1|AR1|LR0|LR1|LR2}`, where
  `M` is the adaptive model and `F` the static one.

`stretch(p)` is `bsc_stretch_table[p]` and `squash(s)` is `bsc_squash_table[2048 + s]`. Arithmetic is on 32-bit
signed integers with `>>` arithmetic. Where a value is stored as 16 bits it wraps to a signed 16-bit value, and the
mixer products wrap modulo 2^32. `tests/bwt_reference.py` is the independent decoder.

### 22.1 Stream

```
stream := flags u8 | [lzp_bits u8 | lzp_min u8] | index u32 | rlog u8 | k u8 | sample u32 × k | qlfc
```

- `flags` bits 0-1 select the QLFC model: 1 static, 2 adaptive. Bit 2 means LZP was applied. Refuse other bits, and a
  model other than 1 or 2.
- With LZP, refuse `lzp_bits` outside 10-28 and `lzp_min` below 16.
- Refuse when `n < 2`, the stream is shorter than 7 bytes, the header does not fit, `rlog` is outside 1-30, or fewer
  than `4k + 1` bytes follow the header.

**Decoding.**
1. Decode the QLFC part (§22.4) to `m` bytes, at most `n`. Refuse unless `m ≥ 2`, `m = n` when there is no LZP, and
   `⌊(m − 1) / 2^rlog⌋ = k`.
2. Refuse unless `1 ≤ index ≤ m` and every sample is in `1..m`.
3. Invert the BWT (§22.6).
4. With LZP, undo it (§22.7) to exactly `n` bytes.

### 22.2 Range decoder

- Input is read as 16-bit little-endian words. When one byte is left, the word is that byte, and past the end words
  are 0.
- **Start:** `range = 2^32 − 1`, and `code` is three words shifted in 16 bits at a time, modulo 2^32.
- **Decoding a bit** with `p`, the 12-bit probability of a 0:
  1. If `range < 2^16`, set `range <<= 16` and shift the next word into `code`.
  2. Let `r = (range >> 12) · p`.
  3. If `code ≥ r`, the bit is 1, `range −= r` and `code −= r`. Otherwise the bit is 0 and `range = r`.
- A **word** is 32 bits decoded with `p = 2048`, most significant first.

### 22.3 Counters and mixers

**Counters** are signed 16-bit cells starting at 2048. With constants `TH0, AR0, TH1, AR1`:
- after a 0: `c += ((4096 − TH0 − c) · AR0) >> 12`;
- after a 1: `c −= ((c − TH1) · AR1) >> 12`.

Two places of the static model (the mantissa and escape bits, §22.5) use the *rounded* form instead:
- after a 0: `c −= (c·AR0 − ((4096 − TH0)·AR0 − 4095)) >> 12`;
- after a 1: `c −= (c·AR1 − TH1·AR1) >> 12`.

**Static model.** The probability is `(c·LR0 + s·LR1 + p·LR2) >> 5` for the char, state and static counters `c, s, p`.

**Adaptive model.** The probability comes from a **mixer**, which has:
- weights `w0 = w1 = 65536` and `w2 = 0`;
- inputs `s0, s1, s2`;
- an index;
- 17 map cells, cell `i` starting at `squash((i − 8)·256)`.

To mix `p0, p1, p2`:
1. `sj = stretch(pj)`.
2. `x = (s0·w0 + s1·w1 + s2·w2) >> 17`, wrapped to 16 bits and clamped to −2047..2047.
3. `index = (x + 2048) >> 8` and `mapped = map[index] + ((map[index+1] − map[index]) · (x & 255) >> 8)`.
4. The probability is `mixed = (3·squash(x) + mapped) >> 2`.

After the bit is decoded:
- Update `map[index]` and `map[index+1]` as counters, with the mixer's `TH`/`AR` constants for that bit value.
- Then `wj −= (LRj · e · sj mod 2^32) >> 16` for j = 0, 1, 2, where `e = mixed − 4095` after a 0 and `mixed − 1` after
  a 1.

The counters of the same step are updated too, with the plain form.

### 22.4 QLFC framing

`qlfc := nblocks u8 | …`
- **One block:** a coded block follows (§22.5).
- **Several blocks:** `nblocks` pairs `(out i32, in i32)` follow, then the blocks' bytes in order.
  - Refuse 0 blocks, a table that does not fit, or a negative size.
  - Refuse a block whose input runs past the stream, or a running output total above the limit.
  - A block with `in = out` is stored. Any other block is coded and must decode to exactly `out` bytes.
  - Bytes after the last block are ignored.
- A coded block decodes on its own: every model starts fresh.

### 22.5 QLFC coded block

A coded block starts with a word, the output length `n'`. Refuse it when it is negative or above the limit.

**MTF header.** Build the MTF table `T[0..255]` rank by rank. Each rank's byte is decoded bit by bit, from bit 7 down
to bit 0, keeping the bits found so far as a prefix:
- A bit is coded (`p = 2048`) only when the candidates under the current prefix include both a 0 and a 1 at that bit.
  A candidate is a byte not yet in the table, or the previous rank's byte.
- Otherwise the bit is the one the candidates allow, and nothing is read.

When a rank's byte equals the previous rank's byte, the table ends:
- `lastRank` is that rank;
- `maxRank` is `⌊log2(rank − 1)⌋` (0 when `rank ≤ 1`);
- the rest of `T` is filled with that byte.

Without such a repeat, `lastRank = 255` and `maxRank = 7`.

**Symbols.** Repeat until `n'` bytes are out. The state is:
- `ch = T[0]`;
- per-byte histories `rankHist[ch]` and `runHist[ch]`, starting at 0;
- the contexts `cR0`, `cR4`, `cRun` and `avg`, starting at 0.

Steps:
1. **Rank state:** `st = model_rank_state_table[cRun << 11 | cR4 << 3 | rankHist[ch]]`.
2. **Rank.**
   - If `avg < 32`, decode the *rank flag*.
     - If it is 0, `rank = 1` and `rankHist[ch] = 0`.
     - Otherwise:
       1. Decode exponent bits with `size` starting at 1. Stop when `size = maxRank` or a 0 is decoded. Each 1
          increments `size`; refuse `size > 7`.
       2. Set `rankHist[ch] = size`.
       3. Decode `size` mantissa bits, most significant first, into `rank`, which starts at 1: `rank = 2·rank + bit`.
   - If `avg ≥ 32`, decode the `maxRank + 1` *escape* bits directly into `rank`, which starts at 0. Refuse `rank = 0`,
     and set `rankHist[ch] = ⌊log2 rank⌋`.
   - Refuse `rank > lastRank`.
3. **MTF update.** Move `ch` to position `rank`, shifting `T[1..rank]` down one place. Then
   `avg = (avg·124 + rank·4) >> 7` and `r = rank − 1`.
4. **Run state:** `st = model_run_state_table[cR0 << 10 | cRun << 6 | min(r,7) << 3 | min(runHist[ch],7)]`.
5. **Run.** Decode the *run flag*.
   - **0:** output one `ch`, and set `runHist[ch] = (runHist[ch] + 2) >> 2` and `cRun = (cRun << 1 | 1) & 15`.
   - **1:**
     1. Decode exponent bits, `size` from 1 until a 0; refuse `size > 30`.
     2. Set `runHist[ch] = (runHist[ch] + 3·size + 3) >> 2`.
     3. Decode `size` mantissa bits into `run`, which starts at 1.
     4. Set `cRun = (cRun << 1 | (run < 3)) & 15`.
     5. Refuse when `run` passes `n'`; otherwise output `run` copies of `ch`.
6. In both cases `cR0 = (cR0 << 1 | (r = 0)) & 7` and `cR4 = (cR4 << 2 | min(r, 3)) & 255`.

**Cells of each bit.** Every bit takes three counters, in the order *char, state, static*: the cell of `ch`, the cell
of `st`, and the shared cell. The adaptive model also takes one mixer. Each counter set has its constant pair `XY`; a
mixer set's constants are those of the same name. `i` is the bit's index within its group.

| Bit | Counter cells (char, state, static) | Constants | Adaptive mixer |
|---|---|---|---|
| rank flag | `RankChar[ch]`, `RankState[st]`, `RankStatic` | `RANK_TC, TS, TP`; probability `TM` | `mixRank[ch]` |
| rank exponent, `size` | `RankExp*[·][size − 1]` | `RANK_EC, ES, EP`; `EM` | `mixRankExp[max(rankHist, size)][size]`, with the history before this symbol |
| rank mantissa, tree node `j` | `RankMant[size]*[·][j]` | `RANK_MC, MS, MP`; `MM`; static: rounded form | `mixRankMant[size]` |
| escape, tree node `j` | `RankEsc*[·][j]` | `RANK_PC, PS, PP`; `PM`; static: rounded form | `mixRankEsc[j]` |
| run flag | `RunChar[ch]`, `RunState[st]`, `RunStatic` | `RUN_TC, TS, TP`; `TM` | `mixRun[ch]` |
| run exponent, `size` | `RunExp*[·][size − 1]` | `RUN_EC, ES, EP`; `EM` | `mixRunExp[max(runHist, size)][size]`, with the history before this symbol |
| run mantissa | `RunMant[size]*[·][j]` | `RUN_MC, MS, MP`; `MM`; static: rounded form | `mixRunMant[size]` |

- The mantissa and escape tree node `j` starts at 1 and becomes `2j + bit`.
- For run mantissas with `size > 5`, `j` instead counts 1, 2, 3, … .
- The adaptive model updates every counter with the plain form.

### 22.6 Inverse BWT

`t` is the QLFC output of `m` bytes, and `index` is the row of the end-of-text marker in the full BWT.
1. Insert the marker at position `index` to get `m + 1` rows. The marker sorts before every byte.
2. With the usual LF mapping, the text's last byte is the byte of row 0. Each earlier byte is the byte of the row
   reached by LF from the previous one.

The samples are a decoding aid. Sample `t` is the row of the suffix that starts at text position `(t + 1)·2^rlog`,
which lets a decoder start `k + 1` chains in parallel. They are only range-checked, and a decoder may ignore them.
When they do not match the text, a decoder that ignores them produces the text, and one that uses them (as 0.0.2 does
on some inputs) produces other bytes, which fail the block checksum. Either way such a frame never decodes to wrong
bytes.

### 22.7 LZP

`lzp := nblocks u8 | …`. The block table works as in §22.4: one block follows directly, or `nblocks` `(out, in)`
pairs, with `in = out` meaning stored. Each coded block starts with an empty hash table of `2^lzp_bits` entries.
1. Copy 4 bytes. Refuse a block shorter than 4 bytes.
2. Let `ctx` be the last 4 output bytes, big-endian, and `h = ((ctx >> 15) ^ ctx ^ (ctx >> 3)) mod 2^lzp_bits`.
3. At each input byte: let `v = table[h]`, then set `table[h]` to the current output length.
   - If the byte is `0xF2` and `v > 0`, read the next byte (refuse when there is none).
     - If it is 255, output `0xF2`.
     - Otherwise it starts a length: `len = lzp_min + bytes`, adding bytes while each one is 254. Refuse when the length
       passes the output limit. Copy `len` bytes from output position `v`, byte by byte (overlap allowed), and recompute
       `ctx` from the last 4 output bytes.
   - Otherwise copy the byte.
4. Refuse when the output would pass its limit.

The LZP output must be exactly `n` bytes.

### 22.8 Test coverage

`tests/bwt_reference.py` decodes every codec-18 block and graph leaf of the corpus: 34 in all, with both QLFC models
and with and without LZP. Blocks without a transform, or under a section-20 transform, are compared with the original.
Blocks under the shuffle are checked against the block checksum.

On mutated corpus streams it agreed with the 0.0.2 C decoder on every accept, refusal and output byte. The exception is
streams whose sampled indexes no longer match the text, as §22.6 allows.

## 23. kimg (codec 31)

A lossless coder for 8-bit images: each sample is predicted from its neighbours and the residual is coded bit by bit
with adaptive binary contexts mixed by a small logistic mixer. All arithmetic is on integers. "Divide" means C
division, which truncates toward zero. `tests/kimg_reference.py` is the independent decoder.

### 23.1 Stream

```
kimg := version u8 | ich u8 | t u8 | 0 u8 | iw u32 | phase u32 | head u32 | npx u32 | 0 u32 | head bytes | tail bytes | coded bytes
```

- `version` is 1 or 2. 0.0.2 writes 2; 1 is read only.
- `ich` is the number of interleaved channels (1-4).
- `t` is the colour transform: 0 none, 1 subtract green, 2 YCoCg-R.
- `iw` is the row length in bytes, and `phase` is the byte column of the first pixel byte.
- The block is `head` stored bytes, `npx` coded pixel bytes, then `tail = n − head − npx` stored bytes.

Refuse when:
- the stream is shorter than 24 bytes;
- `version` is not 1 or 2, `t > 2`, or byte 3 or the last `u32` is not 0;
- `ich` is outside 1-4, `iw` is 0 or not a multiple of `ich`, or `phase ≥ iw`;
- `head > n` or `npx > n − head`;
- `t ≠ 0` and `ich < 3`, or `phase` or `npx` is not a multiple of `ich`;
- the stored bytes do not fit.

The coded bytes decode to `npx` samples `s`. With `t = 0` they are the pixel bytes. Otherwise channels 1 and 2 range
over 0-510, and every whole pixel `k` (a multiple of `ich`) is inverted:
- **t = 1:** `G = s0`, `R = s1 − 255 + G`, `B = s2 − 255 + G`.
- **t = 2:** `Co = s1 − 255`, `Cg = s2 − 255`, `tt = s0 − (Cg >> 1)`, `G = Cg + tt`, `B = tt − (Co >> 1)`, `R = B + Co`.

Refuse a pixel with `R`, `G` or `B` outside 0-255. Channels 3 and up are copied as they are. `V[c]`, the largest value
of channel `c`, is 510 for channels 1 and 2 under a transform, else 255.

### 23.2 Primitives

**Range decoder.** `x1 = 0`, `x2 = 2^32 − 1`, and `x` is the first 4 coded bytes, big-endian. A byte past the end reads
as 0 and increments an overrun count. To decode a bit with `p`, the 12-bit probability of a 1:
1. Let `xm = x1 + ((x2 − x1) >> 12)·p`.
2. The bit is 1 when `x ≤ xm`; then `x2 = xm`. Otherwise `x1 = xm + 1`.
3. While the top bytes of `x1` and `x2` are equal, shift all three left by 8: `x2` takes 255 as its new low byte and
   `x` takes the next byte.

All values are modulo 2^32.

**Squash and stretch.**
- `squash(d)` clamps `d` to ±2047, and for `i = d + 2048` interpolates 33 points:
  `t = 1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047, 2549, 2994, 3348, 3607, 3785, 3901,
  3975, 4024, 4050, 4068, 4079, 4085, 4089, 4092, 4093, 4094`.
  With `w = (i − 2048) & 127` and `j = ((i − 2048) >> 7) + 16`, `squash = 4095` when `j ≥ 32`, else
  `(t[j]·(128 − w) + t[j+1]·w + 64) >> 7`.
- `stretch[p]`, for `p` in 0-4095, is the smallest `d` in −2047..2047 with `squash(d) ≥ p`, and 2047 when there is none.

**Counters** hold a 16-bit probability `q` (start 32768), a count `m` (start 0) and a limit: 255 for the low-mantissa
counters, 250 for all others. `dt[m] = ⌊131072 / (2m + 3)⌋`. After bit `b`:
- `q += ((65535·b − q) · dt[m]) >> 16`, kept to 16 bits;
- then `m += 1` if `m <` the limit.

**Mixed bit.** A *node* of a sample has four counters and a weight row `w[0..4]`.
1. `st[i] = stretch[q_i >> 4]` for i = 0..3, and `st[4] = 256`.
2. `p = squash((Σ w[i]·st[i]) >> 16)`, with a 64-bit sum and arithmetic shift, clamped to 1..4094.
3. Decode the bit with `p`.
4. Then `w[i] += (st[i] · ((b << 12) − p)) >> 12` for all five, and update the four counters.

Weights start at 19660 (`⌊0.3·65536⌋`) for i = 0..3 and 0 for i = 4.

A **direct bit** uses one counter: `p = q >> 4` clamped to 1..4094. Decode, then update the counter.

### 23.3 Sample loop

Samples are numbered `k = 0 … npx − 1`. Sample 0 sits at byte column `x = phase` and channel `c = phase mod ich`, and
row parity starts at 0. After each sample, `x` advances. At `x = iw`, `x` returns to 0, the parity flips and `c`
returns to 0; otherwise `c` advances modulo `ich`.

**Neighbours.** Each is a sample already decoded.
- `W = s[k−ich]` if `x ≥ ich` and `k ≥ ich`.
- `N = s[k−iw]` if `k ≥ iw`.
- `NW = s[k−iw−ich]` if N exists, `x ≥ ich` and `k ≥ iw+ich`.
- `NE = s[k−iw+ich]` if `k+ich ≥ iw`, `x+ich < iw` and `k ≥ iw−ich`.
- `WW = s[k−2ich]` if `x ≥ 2ich` and `k ≥ 2ich`.
- `NN = s[k−2iw]` if `k ≥ 2iw`.
- `NNE = s[k−2iw+ich]` if both NN and NE exist.

Missing neighbours default as follows:
- `N` is `W` (or 0 when W is missing too);
- `W` is `N`, and so are `NW` and `NE`;
- `WW` is `W`, `NN` is `N`, and `NNE` is `NE`.

**Predictors.**
- `P0 = W + N − NW`.
- `P1` is the median predictor of LOCO-I: `min(W,N)` if `NW ≥ max(W,N)`, `max(W,N)` if `NW ≤ min(W,N)`, else `P0`.
- `P2 = (3W + 3N − 2NW + NE − NN + WW + 2) >> 2`.
- `P3 = N + NE − NNE`, `P4 = W + NE − N`, `P5 = N`, `P6 = W`.
- `P7 = P0 + E0`, `P8 = P1 + E1`, `P9 = P2 + E2`. `E0..E2` are, for channel `c > 0` of the same pixel, the
  previous channel's `v − P0`, `v − P1` and `v − P2`, and 0 for the first channel of a pixel.

**Error memory.** For each byte column and row parity the decoder keeps 11 values: the 10 predictors' absolute errors
and the residual's magnitude, all 0 at the start.
- `eW` is the current parity's entry at `x − ich`, and `eWW` its entry at `x − 2ich`.
- `eN`, `eNW` and `eNE` are the other parity's entries at `x`, `x − ich` and `x + ich`.
- Each is all zeros when its neighbour is missing. `eWW` is all zeros in version 1.
- Only entries this block's samples wrote are ever read, so a decoder need not keep `2·iw` of them: when
  `phase + npx ≤ 2·iw` the run never reaches a third row, and one entry per sample (`npx`) holds them all.

**Prediction.**
1. For predictor `i`, `s_i = o + eW[i] + eN[i] + eNW[i] + eNE[i] + eWW[i]`, where `o` is 4 in version 2 and 1 in
   version 1. Its weight is `⌊2^44 / s²⌋` with `s = min(s_i, 16383)`; for `s = 0` it is the weight of 1.
2. `pr0 = (Σ weight·P_i + ⌊Σ weight / 2⌋) / Σ weight`.
3. **Expected error:** `ee = 2·eW[10] + 2·eN[10] + eNW[10] + eNE[10]`, plus `2·|r'|` when `c > 0`, where `r'` is the
   previous channel's residual. The bucket `a` is the number of thresholds `1, 3, 6, 10, 16, 24, 36, 54, 80, 120, 200`
   that are `≤ ⌊ee / 2⌋` (0-11).
4. **Bias.** Let `g1 = N − NW`, `g2 = W − NW` and `sc = sgn(g1) + 1 + 3·(sgn(g2) + 1)`. With the bias cell
   `(sum, count)` of `(c, a, sc)`, add `(sum ± ⌊count/2⌋) / count` to `pr` when `count > 0` (`+` when `sum ≥ 0`).
5. `P = clamp(pr, 0, V[c])`.

**Contexts.** `q8(v)` maps `|v|` to 0, 1, 2, 3, 4, 5, 6, 7 for 0, 1, 2, ≤4, ≤8, ≤16, ≤32 and above.
`tx = sc + 9·(sgn(NE − N) + 1)`. The four counter rows of the sample are:
- `T0[c][a]`;
- `T1[c][q8(eW[10])][q8(eN[10])]`;
- `T2[c][tx][a >> 1]`;
- `T3[c][q8(r') if c > 0 else q8(eNW[10])][q8(eNE[10])]`.

Each row has 27 nodes, and the weight row is `Wt[c][a][node]`.

**Residual.** Decode a folded value `u`:
1. Node 0 gives 1 for `u = 0`.
2. Otherwise decode the bit length `L` from 0, while `L < LM` and node `1 + L` gives 1. `LM` is 8 when `V[c] > 255`,
   else 7. Then `u = 2^L`.
3. If `L ≥ 1`, node `9 + L` gives bit `L − 1`. If `L ≥ 2`, node `18 + L` gives bit `L − 2`.
4. Bits `L − 3` down to 0 are direct bits with counter `Low[c][L][bit]`.
5. Refuse `u > V[c]`, or an overrun count above 8.

**Unfold.** Let `m = min(P, V − P)`.
- `u = 0` gives 0.
- `u ≤ 2m` gives `+(u+1)/2` for odd `u` and `−u/2` for even `u`.
- Larger `u` gives `u − m`, positive when `P < V − P`, else negative.

The sample is `v = P + unfold(u)`.

**Updates.**
- Bias cell: `sum += v − pr0` and `count += 1`. When `count` reaches 512 (64 in version 1), divide both by 2.
- Error memory at the current parity and `x`: `|v − clamp(P_i, 0, V[c])|` for i = 0..9, and `|v − P|` for entry 10.
- For the next channel of the same pixel, `E0..E2` and `r' = v − P`. After the last channel all four become 0.

### 23.4 Test coverage

`tests/kimg_reference.py` decodes the three kimg blocks of the corpus to their originals: one channel, three channels,
and three channels with transform 1. Against the 0.0.2 C decoder, mutated streams covering 1-4 channels, transforms
0-2 and version 1 were decoded identically.

## 24. Context mixing (codecs 7, 17 and 25)

Codec 7 (CM) codes each bit of the output with a probability that several context models predict and two to five
mixers combine. Codec 17 (CMI) is the same coder with contexts taken from an image's neighbouring samples, and codec 25
(CMP) cuts a block into parts and codes each with its own codec-7 stream. There are four models. Model 1 is the
smallest. Model 2 adds contexts, two mixers, a learned final mixer and a third APM. Model 3 adds more contexts and a
better match model. Model 4 keeps a chosen subset of model 3's contexts in smaller tables, with a 16-bit mixer.

All arithmetic is on integers. Hashes and the coder's registers are modulo 2^32. `>>` on a negative value is an
arithmetic shift (rounds toward −∞). "Divide" means integer division of non-negative values. `tests/cm_reference.py`
is the independent decoder. The mixer priors are normative data: `tests/format_tables/cm_prior.json`, copied verbatim
from `src/codecs/cm_prior.inc` at tag `v0.0.2`.

### 24.1 Streams

**Codec 7.** A `size` u32 (little-endian) comes first. Its low 28 bits must equal the block length `n`, and its top
4 bits `f` select the header. Blocks of 2^28 bytes or more always use the legacy model-1 header. This section covers
only shorter blocks.

| `f` | header | model | tables | coded bytes start at |
|---|---|---|---|---|
| 0 | `size` | 1 | legacy, `bb` = 20 | 4 |
| 1-7 | `size` | 1 | legacy, `bb = f + 15` | 4 |
| 9-15 | `size` | 2 | legacy, `bb = (f & 7) + 15` | 4 |
| 8 | `size`, `mb << 4 \| g` | see below | see below | 5 |

With `f = 8`, the fifth byte holds a model nibble `mb` and a low nibble `g`:
- `mb` 3, 5, 6, 7: model 3, 1, 2, 3, with `bb = g + 15`. Nibble 3 uses the legacy tables; 5, 6, 7 use the exact tables.
- `mb` 14, 15: models 2 and 3 with the exact tables and `bb = g + 15`. Three tune bytes `b0 b1 b2` follow, and the
  coded bytes start at 8.
- `mb` 9: model 4, with exact tables and size shift `s = g + 2`. `b0 b1 b2` follow, then a context mask u32, and the
  coded bytes start at 12. This header is read only when the stream has at least 16 bytes.

Refuse when:
- the stream is shorter than 8 bytes;
- `f = 8` and the stream is shorter than 9 bytes, or `mb` is none of 3, 5, 6, 7, 9, 14, 15;
- `mb` is 14 or 15 and the stream is shorter than 12 bytes or `b2 > 1`;
- `mb` is 9 and `b2 > 2`, or the mask has bit 0, 30 or 31 set;
- the low 28 bits of `size` differ from `n`;
- the model is not 4 and `bb` is outside 16-22.

A decoder may also refuse, before allocating, a stream whose tables exceed the frame's declared working set
(section 11). Streams without tune bytes use `b0 = b1 = b2 = 0`.

**Codec 17.**

```
cmi := iw u32 | ih u32 | ich u8 | size u32 | coded bytes
```

- `iw` is the row length in bytes, `ih` the number of bytes before the first pixel, and `ich & 127` the number of
  interleaved channels.
- Bit 7 of `ich` selects the exact tables; without it the legacy tables are used.
- `size` is read as for codec 7 with `f & 8` set and `bb = (f & 7) + 15`. The coded bytes start at 13.
- The image model has model 2's tables and mixers.

Refuse when:
- the stream is shorter than 17 bytes;
- the size does not match `n`, `f & 8` is clear, or `bb` is outside 16-22;
- `iw = 0`, the channel count is outside 1-4, `iw <` channels, or `ih > n`.

**Codec 25.**

```
cmp := 0 u8 | parts uv | parts × (raw uv | coded uv) | the parts' codec-7 streams, concatenated
```

`uv` is the LEB128 varint of section 14.1. Part `k` decodes its codec-7 stream to `raw_k` bytes, and the parts follow
one another in the block.

Refuse when:
- the stream is shorter than 2 bytes, or the version is not 0;
- `parts` is outside 1-256;
- a `raw_k` is 0 or more than the bytes still unassigned, or a `coded_k` exceeds the stream length;
- the `raw_k` do not add up to `n`;
- a part runs past the end of the stream, or bytes follow the last part;
- any part fails to decode.

Encoders write model 4 or model 1 parts. Columns of a transposed table (plan type 1) are one example.

### 24.2 Fixed tables

**Bit histories.**
- A state is a triple (`n0`, `n1`, last bit). State 0 is (0, 0, 0).
- After bit 1, `n1 = min(n1 + 1, 24)`, and if `n0 > 2` then `n0 = (n0 + 1) / 2`. After bit 0 it is the same with the
  roles swapped.
- States are numbered by breadth-first search from state 0, trying bit 0 before bit 1 and giving each new triple the
  next number. There are 215 states.
- `next[s][y]` is the transition. Numbers 215-255 have `n0 = n1 = 0` and `next = 0`.

**Squash, legacy.**
- The 33 knots are `K[k] = ⌊4096 / (1 + e^((16 − k)/2))⌋` for k < 16, `K[16] = 2047`, and `K[32 − k] = 4095 − K[k]`.
- `squash(x)` is 4095 for `x ≥ 2048` and 1 for `x ≤ −2048`.
- Otherwise, with `i = (x + 2048) >> 7` and `w = (x + 2048) & 127`, `squash(x) = (K[i]·(128 − w) + K[i+1]·w + 64) >> 7`.
- `SQ[x]` for `x` in −2048..2047 is `squash(x)` clamped to 1..4095.

**Squash, exact.**
- `SQ[x]` is `⌊4096 / (1 + e^(−x/256)) + 0.5⌋` clamped to 1..4095.
- No value lies within 0.00017 of a rounding boundary, so any correctly rounded `exp` gives the table.

**Stretch.** For each table, `ST[p]` (p = 0..4095) is the smallest `x` in −2047..2047 with `SQ[x] ≥ p`, else 2047.
`sq(x)` means `SQ[x]` after clamping `x` to −2047..2047.

**Other tables.**
- `rcp[i] = 655360 / (10i + 16)` for i < 64, and `srcp[i] = 655360 / (10i + 15)` for i < 1024.
- `pri[s] = n0 + n1`.
- `dx[s]`: let `c = min(n0 + n1, 7)`. It is 0 when both counts are non-zero or both are zero, `128(c + 1)` when only
  `n1` is non-zero, and `−128(c + 1)` when only `n0` is.

`hmix(a)`: `a ^= a >> 15; a *= 0x2C1B3C6D; a ^= a >> 12; a *= 0x297A2D39; a ^= a >> 15`, all modulo 2^32.

### 24.3 State

**Context slots.** Slot 0 is the order-1 direct counter. The other slots are hashed contexts, and slot `k` holds
context `mid[k]`:
- Model 1: contexts 1-15 (`nm = 16` slots).
- Model 2 and the image model: contexts 1-20 (`nm = 21`).
- Model 3: contexts 1-29 (`nm = 30`).
- Model 4: the contexts whose mask bit is set, in increasing order.

The mixers have `ni = 2·nm + 3` inputs.

**Hashed tables, models 1-3 and the image model.**
- Context `i` has `2^b` buckets of 16 words. `b = bb`, except for `i ≥ 16` with `bb > 18`, where
  `b = bb − 1 − (i ≥ 25)`.
- Word 0 of a bucket is `check << 16 | priority`. Words 1-15 are counters for the 15 nodes of a nibble's binary tree.
- A counter word is `p << 16 | state << 8 | count`: a 16-bit probability, a bit-history state and a count of 0-15.
- All words start at 0.

**Hashed tables, model 4.**
- Context `i` has `L_i` lines of 64 bytes. `L_i = n >> s`, then `>> 1` for contexts 16-24 or `>> 2` for 25-29,
  clamped to 2^12..2^22.
- Bytes 0-3 of a line are the check bytes of its four buckets. Bucket `j` holds 15 state bytes at `4 + 15j` to
  `18 + 15j`, one per node.
- All bytes start at 0.

**Direct counters.** 65536 counter words, each starting at `0x80000000`.

**State maps.**
- Each slot has 2048 entries indexed by `state | bitpos << 8`. An entry is `p << 10 | count`, with a 22-bit
  probability.
- Entry `j` of every slot starts with `p = ((2n1 + 1) << 22) / (2(n0 + n1) + 2)` for state `j & 255` and count 0.

**Mixers.** Each mixer has one weight row per selector value. Every row starts as a copy of that mixer's template:

| mixer | rows | selected by |
|---|---|---|
| `W1` | 768 | `c0 + 256·class` |
| `W2` | 128 | `(ml·8 + bitpos)·4 + sel2` |
| `W3` (models 2-4) | 2048 | `sel3 << 3 \| bitpos` |
| `W4` (models 2-4) | 65536 | `c0 \| sel4 << 8` |
| `WF` (models 2-4) | 1024 | `c0 \| ml << 8` |

`WF` is the final mixer, with five weights.

**Templates.** Each prior row has 63 inputs, and a value is used times 4.
- Models 1-3 and the image model: every weight is 2^14, and `WF` is `2^14, 2^14, 2^14, 2^14, 0`.
- With `b2 = 1`, models 2 and 3 take row `r` of `cm_prior[0]` (model 2) or `cm_prior[1]` (model 3) as `W1`-`W4`
  (inputs 0 to `ni − 1`), and the first five values of row 4 as `WF`.
- Model 4 weights are 16-bit, with 4096 = 1.0. Every weight is 1024, and `WF` is as above.
- With `b2 ≥ 1`, model 4 uses `P = cm_prior4[b2 − 1]`. Input `j` of `W1`-`W4` takes `clamp((4·P[r][q]) >> 4, −32768,
  32767)`, where `q` is the model-3 input it stands for:
  - `mid[k]` for input `k`;
  - `30 + k` for input `nm + k` (k < 3);
  - `33 + mid[k]` for input `nm + 3 + k`.
- With `b2 ≥ 1`, `WF` is four times the first five values of `P[4]`.

**APMs.**
- An APM has 33 cells of 16 bits per selector value: `A1` (256 values), `A2` (65536) and, for models 2-4, `A3`
  (65536).
- Every cell `j` starts at `16·sq(128(j − 16))`.

**Match counters.** 64 counters of 17 bits, each starting at 2^15.

**Learning settings** come from `b0` and `b1`. Each takes one value from a list of four, indexed by a 2-bit field:

| field | setting | values |
|---|---|---|
| `b0 & 3` | mixer shift `lr` | 12, 11, 13, 14 |
| `b0 >> 2 & 3` | counter limit `lim` | 2, 1, 3, 4 |
| `b0 >> 4 & 3` | APM shift `ash` | 13, 12, 14, 15 |
| `b0 >> 6` | match shift `msh` | 6, 5, 7, 8 |
| `b1 & 3` | rate floor `lrk` | 20, 12, 28, 40 |
| `b1 >> 2 & 3` | decay shift `lrd` | 13, 12, 14, 16 |
| `b1 >> 4 & 3` | state-map limit `smlim` | 255, 127, 511, 1023 |
| `b1 >> 6` | final weights `fw` | (2,2,2,2), (4,1,1,2), (1,2,2,3), (3,1,2,2) |

Counters use `rate[c] = rcp[c·lim]`.

**History.**
- `buf` holds the decoded bytes. `pos` is their count, `c0` the partial byte with a leading 1 (1 at a byte start), and
  `bitpos` 0-7.
- `c4` holds the last four bytes (the low byte is the latest), and `c8` the four before.
- Every other variable below starts at 0.

### 24.4 Coding a bit

**Bucket lookup.** At `bitpos` 0 and 4, every hashed slot `k ≥ 1` looks up its bucket with
`h = hmix(H[mid[k]] + nib)`. `nib` is 0 at `bitpos` 0 and `(c0 & 15)·0x5BD1E995` at `bitpos` 4.

*Models 1-3 and the image model:*
1. Let `i = h >> (32 − b)` and `chk = h & 0xFFFF`.
2. Take bucket `i` if its check equals `chk`, else bucket `i ^ 1` if its check equals `chk`.
3. Otherwise empty the bucket with the smaller priority (bucket `i` on a tie): set word 0 to `chk << 16` and words
   1-15 to `0x80000000`.

*Model 4:*
1. Take line `(h·L) >> 32` and `chk = h & 255`.
2. Take the first bucket whose check byte equals `chk`.
3. Otherwise empty the bucket `j` with the smallest `pri` of its first state byte (the first on a tie): zero its 15
   state bytes and set its check byte to `chk`.

**Node and selectors.**
- `node = (c0 & (2^bitpos − 1)) | 2^bitpos` for `bitpos < 4`. With `t = bitpos − 4` it is `(c0 & (2^t − 1)) | 2^t`.
- `c1` is the last byte (`c4 & 255`); the image model uses `i_pred` instead.
- `class` is 0 when `c1 | 32` is a letter, 1 for a digit and 2 otherwise; the image model uses `i_cls`.
- `ml` is 0 without a match, else 1, 2 or 3 for match lengths below 16, below 32, and longer.

**Inputs.** `x` has `ni` entries.
- Slot 0 is the direct counter `D[c0 | c1 << 8]`.
- Slot `k ≥ 1` is the bucket's node `node`: a counter word in models 1-3, a state byte in model 4.
- For each slot, let `st = state | bitpos << 8`, where `state` is bits 8-15 of a counter word or the state byte.
  `x[nm + 3 + k] = ST[map_k[st] >> 20]`, the top 12 bits of the map entry's probability.
- For a counter word, `x[k] = ST[word >> 20]`.
- For a state byte (model 4, slots `k ≥ 1`), `x[k] = dx[state]`.

**Match input.** The match model (24.6) holds `mlen` and `mptr`.
- With `mlen > 0` and the top `bitpos` bits of `buf[mptr]` equal to the decoded bits of this byte (`(buf[mptr] + 256)
  >> (8 − bitpos) = c0`), the expected bit is `e = (buf[mptr] >> (7 − bitpos)) & 1`.
- `l = min(mlen, 31)`. Models 3 and 4 refine `mlen ≥ 16` into the class 16 + the number of these bounds that `mlen`
  reaches: 24, 32, 48, 64, 96, 128, 192, 256, 384, 512, 768, 1024, 1536, 2048, 4096.
- Counter index `mi = 2l + e`. `x[nm] = ST[clamp(M[mi] >> 4, 1, 4095)]`, and `x[nm + 1]` is `16l` if `e = 1`, else `−16l`.
- Without an expected bit, `x[nm] = x[nm + 1] = 0`.
- `x[nm + 2] = 64`.

**Mixers.**
- Selectors: `sel2` is `c1 >> 6` (image: `i_act`), `sel3` is byte 2 of `c4` (image: `i_n`), and `sel4` is `c1`
  (image: `i_med`).
- Model 1: `d_r = (Σ W_r[i]·x[i]) >> 16` for `W1` and `W2`. `pr_r = sq(d_r)`, and `t = (d_1 + d_2) >> 1`.
- Models 2 and 3, image: `d_r = (Σ W_r[i]·x[i]) >> 16` for the four mixers.
- Model 4: pad `x` with a zero to an even length. For each mixer, `d_r = (Σ_pairs ((x[2j]·W[2j] + x[2j+1]·W[2j+1]) >> 8))
  >> 4`.
- Models 2-4 then clamp each `d_r` to ±2047, and `pr_r = sq(d_r)`.
- They compute `t = (WF[4]·256 + Σ_r WF[r]·d_r) >> 16`, clamped to ±2047, and `prf = sq(t)`.

**APMs.**
1. Clamp `t` to ±2047. `mixed = sq(t)`, `lo = (t + 2048) >> 7`, and `wt = (t + 2048) & 127`.
2. `p1` interpolates `A1[c0]` and `p2` interpolates `A2[(c0 | c1 << 8) & 0xFFFF]`, each as
   `(a[lo]·(128 − wt) + a[lo+1]·wt) >> 11`.
3. Model 1: `p = (mixed + p1 + p2) / 3`.
4. Models 2-4: `p3` interpolates `A3[hmix(v·0x9E3779B1 + c0·0x85EBCA6B) >> 16]`, where `v` is `c4 & 0xFFFF`
   (image: `i_wn`). Then `p = (fw0·mixed + fw1·p1 + fw2·p2 + fw3·p3 + 4) >> 3`.
5. Clamp `p` to 1..4095.

**Arithmetic decoder.**
- `low = 0`, `high = 2^32 − 1`, and `code` is the first four coded bytes, big-endian.
- `mid = low + (((high − low)·p) >> 12)`. The bit `y` is 1 when `code ≤ mid`; then `high = mid`. Otherwise
  `low = mid + 1`.
- After the updates below, while `(low ^ high) < 2^24`:
  - `low <<= 8`;
  - `high = high << 8 | 255`;
  - `code = code << 8 | the next byte`.
- A byte past the end reads as 255 and counts as padding. Refuse when the padding exceeds 8 at the start of a byte or
  at the end.

### 24.5 Updates after a bit

1. **State maps.** For each slot's entry `(p, c)`: `p += (((y << 22) − p)·srcp[c]) >> 16`, capped at 2^22 − 1. Then
   `c += 1` if `c < smlim`.
2. **Counter words** (slot 0 always, slots `k ≥ 1` in models 1-3):
   - `p += ((65535y − p)·rate[c]) >> 16`, clamped to 0..65535;
   - `state = next[state][y]`;
   - `c = min(c + 1, 15)`.
3. **Model-4 state bytes** become `next[state][y]`.
4. **Bucket priorities** (models 1-3): each looked-up bucket's priority increases by 1, up to 65535.
5. **Match counter.** If an expected bit was used, `M[mi] += ((y << 16) − M[mi]) >> msh`.
6. **Mixers.** Let `e_r = (y << 12) − pr_r`.
   - Model 1: `W_r[i] += (x[i]·e_r) >> lr`.
   - Models 2-4: let `k = max(64 − (pos >> lrd), lrk)` and `e_r = (e_r·k) >> 4`.
   - Models 2 and 3, image: `W_r[i] += (x[i]·e_r) >> lr`.
   - Model 4: `W_r[i] = clamp(W_r[i] + ((x[i]·(e_r >> (lr − 11)) + 2^14) >> 15), −32768, 32767)`.
   - Then `WF[r] += (xf[r]·((y << 12) − prf)) >> 12` for r = 0..4, where `xf` is the clamped `d_1..d_4` and 256.
7. **APMs.** `A3` (models 2-4), then `A1` and `A2`:
   - `a[lo] += ((g − a[lo])·(128 − wt)) >> ash`;
   - `a[lo+1] += ((g − a[lo+1])·wt) >> ash`;
   - `g = 65535y`.
8. **Broken match.** If the expected bit differed from `y`, `mlen` becomes 0. In models 3 and 4, first set `mrec` to
   8 if `mlen ≥ 16`, else `max(mrec − 1, 0)`.
9. `c0 = c0 << 1 | y`. After the eighth bit, the byte `c = c0 & 255` is decoded:
   - `buf[pos] = c` and `pos += 1`;
   - `c8 = c8 << 8 | c4 >> 24` and `c4 = c4 << 8 | c`;
   - `c0 = 1`;
   - the contexts of 24.6 are computed.

### 24.6 Contexts after a byte

**Words.** If `c | 32` is a letter or `c ≥ 128`, `word = (word + (c | 32) + 1)·0x3D4D51CB`. Otherwise, when
`word ≠ 0`, it shifts out: `word2 = word1`, `word1 = word`, `word = 0`.

**Record length.**
1. Let `d = pos − last[c]`.
2. If `last[c] ≠ 0`, `d = dist[c]` and `2 ≤ d < 65536`:
   - if `d = cand`, increment `cnt` up to 255, and set `rlen = d` once `cnt ≥ 8`;
   - else if `cnt > 0`, decrement it;
   - else `cand = d` and `cnt = 1`.
3. Then `dist[c] = d` and `last[c] = pos`.
4. With `r = rlen`, `ab = buf[pos − r]` and `ab2 = buf[pos − 2r]` when those positions exist and `r ≠ 0`, else 0.
   `col = min(pos mod r, 4095)` when `r ≠ 0`, else 0.

**Indirect.** With `p1 = c4 >> 8 & 255` and `p2 = c4 >> 8 & 0xFFFF`:
- `I1[p1] = (I1[p1] << 8 | c) & 0xFFFF`;
- `I2[p2] = (I2[p2] << 8 | c) & 0xFFFF`.

**Lines.**
- At `c = 10`, `line1 = line0` and `line0 = pos`.
- Let `col = pos − line0` and `plen = line0 − line1`.
- `above = buf[line1 + col]` if `col < plen`, else 0, and `above2 = buf[line1 + col + 1]` if `col + 1 < plen`,
  else 0.

**Context hashes.** The variables above are updated first, then the hashes. All products are modulo 2^32, `A = 0x9E3779B1`, `B = 0x85EBCA6B`, `C = 0xC2B2AE35` and `E = 0x2545F491`.

| i | `H[i]` |
|---|---|
| 1 | `hmix((c4 & 0xFF) + 0x1000000)` |
| 2 | `hmix((c4 & 0xFFFF) + 0x2000000)` |
| 3 | `hmix((c4 & 0xFFFFFF)·A + 3)` |
| 4 | `hmix(c4·A + 4)` |
| 5 | `hmix(hmix(c4) + (c8 & 0xFFFF)·B + 5)` |
| 6 | `hmix(word·0x27D4EB2F + word1·0x165667B1 + 6)` |
| 7 | `hmix((c4 & 0xFF00FF00)·A + 7)` |
| 8 | `hmix(hmix(c4·A) + (c8 & 0xFF)·B + 8)` |
| 9 | `hmix(hmix(c4 + 0x51ED27) + (c8 & 0xFFFFFF)·C + 9)` |
| 10 | `hmix((above << 8 \| above2)·A + (min(col, 255) << 20) + 10)` |
| 11 | `hmix((above << 16 \| (c4 & 0xFFFF))·B + 11)` |
| 12 | `hmix(word·E + 12)` |
| 13 | `hmix(word·A + word1·B + word2·C + 13)` |
| 14 | `hmix((I1[c] << 8 \| c)·A + 14)` |
| 15 | `hmix((I2[c4 & 0xFFFF] << 16 \| (c4 & 0xFFFF))·B + 15)` |
| 16 | `hmix((c4 & 0xFFFF0000)·A + 16)` |
| 17 | `hmix((c4 & 0xFF00)·B + 17)` |
| 18 | `hmix((ab << 16 \| ab2 << 8 \| (r ≠ 0))·A + r·B + 18)` |
| 19 | `hmix((ab << 8 \| (c4 & 0xFF))·C + r·A + 19)` |
| 20 | `hmix((col << 8 \| (c4 & 0xFF))·E + r·B + 20)` |

Row 10 uses the line column, and row 20 the record column.

**Structure (models 3 and 4).**
1. A token byte is a digit, a letter, `_`, `-`, `.` or any byte ≥ 128. On a token byte, `tok = (tok + c + 1)·0x2F0B3A55`.
2. On any other byte:
   - if `tok ≠ 0`: `ltok = tok`; if `lt` is set, then `key = tok`; then `tok = 0`;
   - if `c` is `:` or `=` and `ltok ≠ 0`: `key = ltok`;
   - `lt` is set when `c` is `<`, or when `c` is `/` and `lt` was set.
3. At `c = 10`:
   - copy all 32 field starts `fs` into `pfs`;
   - `pfn = fidx + 1`, `pls = ls` and `ls = pos`;
   - `fidx = 0`, `fs[0] = 0`, `key = 0` and `ltok = 0`.
4. At a space, `,`, tab, `;` or `|` with `fidx < 31`: `fidx += 1` and `fs[fidx] = pos − ls`.
5. When `fidx < pfn`, let `a = pls + pfs[fidx] + (pos − ls) − fs[fidx]`. If `pls ≤ a < ls`, then `fa = buf[a]`, and
   `fa1 = buf[a + 1]` when `a + 1 < ls` (else 0). Otherwise `fa = fa1 = 0`.

| i | `H[i]` |
|---|---|
| 25 | `hmix(key·A + (c4 & 0xFF)·B + 25)` |
| 26 | `hmix(key·C + tok·A + 26)` |
| 27 | `hmix((fidx << 16 \| (c4 & 0xFFFF))·A + 27)` |
| 28 | `hmix((fidx + 1)·B + tok·C + 28)` |
| 29 | `hmix((fa << 16 \| fa1 << 8 \| fidx)·A + (c4 & 0xFF)·E + 29)` |

**Orders 12 and 20 (models 3 and 4).**
- `H[21] = 21` and `H[22] = 22`, then `h = 0`.
- For `k = 1 … min(pos, 20)`, `h = (h + buf[pos − k] + 1)·0x2F0B3A55`. At `k = 12`, `H[21] = hmix(h + 21)`. At
  `k = 20`, `H[22] = hmix(h + 22)`.

**Image model (codec 17).** After the hashes above, `H[1..20]` are replaced.
- `q = pos`. Let `ch` be the channel count and `w = iw`.
- `I(d) = buf[q − d]` if `q ≥ d + ih`, else 0. `cl()` clamps to 0..255.
- Neighbours: `W = I(ch)`, `N = I(w)`, `NW = I(w + ch)`, `WW = I(2ch)`, `NN = I(2w)`, `P1 = I(1)`, `P2 = I(2)`,
  `W1 = I(ch + 1)`, `N1 = I(w + 1)`.
- `NE = I(w − ch)` and `NNE = I(2w − ch)` when `w > ch`, else 0.
- `ci = (q − ih) mod ch` when `q ≥ ih`, else 0.
- `grad = cl(W + N − NW)`. `med` is `min(W, N)` if `NW ≥ max(W, N)`, `max(W, N)` if `NW ≤ min(W, N)`, else `grad`.
  `avg = (W + N + 1) >> 1`.
- `act` counts how many of 3, 8, 16, 32, 64, 128, 256 the sum `|W − NW| + |N − NW| + |N − NE|` reaches (0-7).
- `icp` is `cl(W + P1 − W1)` when `ci > 0`, else `grad`. `icn` is `cl(N + P1 − N1)` when `ci > 0`, else `avg`.
- `H[i] = hmix(v_i·A + ci·A + i·B)`, with:

| i | `v_i` |
|---|---|
| 1 | `W << 8 \| N` |
| 2 | `N << 8 \| NE` |
| 3 | `W << 8 \| NW` |
| 4 | `grad << 3 \| act` |
| 5 | `med << 3 \| act` |
| 6 | `W << 16 \| N << 8 \| NW` |
| 7 | `W << 16 \| N << 8 \| NE` |
| 8 | `N << 8 \| NN` |
| 9 | `W << 8 \| WW` |
| 10 | `(cl(2W − WW) >> 2) << 6 \| cl(2N − NN) >> 2` |
| 11 | `avg << 6 \| ((W − N + 256) & 511) >> 3` |
| 18 | `(grad >> 1) << 7 \| med >> 1` |
| 19 | `(W >> 3) << 20 \| (N >> 3) << 15 \| (NE >> 3) << 10 \| (NW >> 3) << 5 \| P1 >> 3` |
| 20 | `(icp + icn + 1) >> 1` |

Rows 12-17 depend on `ci`:

| i | `ci > 0` | `ci = 0` |
|---|---|---|
| 12 | `icp << 3 \| act` | `cl(N + NE − NNE) << 3 \| act` |
| 13 | `icp << 8 \| P1` | `cl(W + NE − N)` |
| 14 | `P1 << 8 \| W` | `NW << 8 \| NE` |
| 15 | `P1 << 8 \| N` | `((W + NE) >> 1) << 6 \| N >> 2` |
| 16 | `P1 << 8 \| P2` | `(W >> 2) << 18 \| (N >> 2) << 12 \| (NW >> 2) << 6 \| NE >> 2` |
| 17 | `icn << 8 \| W` | `WW << 8 \| NN` |

The selectors for the next byte are:
- `i_pred = icp` and `i_cls = min(ci, 2)`;
- `i_act = act >> 1`, `i_n = N` and `i_med = med`;
- `i_wn = W << 8 | N`.

### 24.7 Match model

The match model runs after the contexts, once `pos ≥ 6`.
1. Let `hh = hmix(c4 ^ ((c8 & 0xFFFF)·A)) & mask`. `mask` is 2^22 − 1 in models 1-3. In model 4 it is 2^m − 1 for the
   smallest `m` in 16-22 with `2^m ≥ n` (22 at most).
2. If `mlen > 0`: `mptr += 1`, and `mlen += 1` up to 65535.
3. Otherwise take `cand = T[hh]` (0 when empty). `len(a)` is the number of equal bytes going backwards from `buf[a − 1]`
   and `buf[pos − 1]`, at most `min(a, 400)`.
   - **Models 1 and 2, image:** if `cand > 0` and `len(cand) ≥ 6`, then `mlen = len(cand)` and `mptr = cand`.
   - **Models 3 and 4:** follow the chain from `cand` through `prev[cand]`, at most 16 positions while `cand > 0`. Keep
     the first position with the longest `len`, and stop early at 400. If the best length is ≥ 6, take it.
4. **Models 3 and 4:** if nothing was taken, `mrec > 0` and `mptr + 1 < pos`, then `mptr += 1` and `mlen = 1`. Set
   `prev[pos] = T[hh]`.
5. `T[hh] = pos`. If `mlen > 0` and `mptr ≥ pos`, `mlen = 0`.

**Expected-byte contexts (models 3 and 4).**
- `eb = buf[mptr]` when `mlen > 0`, else 256.
- `lq` counts how many of 1, 8, 12, 16, 24, 32, 64 `mlen` reaches (0-7).

| i | `H[i]` |
|---|---|
| 23 | `hmix((eb << 3 \| lq)·A + (c4 & 0xFF)·B + 23)` |
| 24 | `hmix((eb << 3 \| lq)·C + (c4 & 0xFFFF)·A + 24)` |

Before the first byte, every `H[i]` is 0.

### 24.8 Test coverage

`tests/cm_reference.py`, in `make check` (about 40 s):
- decodes the 21 vectors in `tests/vectors/cm/` whole. They were written by the 0.0.2 encoder functions and checked
  by its decoders, and cover:
  - models 1, 2 and 3 with legacy and exact tables, and with tune bytes, with and without the prior;
  - model 4 with all contexts, none, three, and the binary set, with priors 0-2;
  - the image model with 1-4 channels, a header, and legacy tables;
  - CMP with model 1 and model 4 parts.
- decodes the first 1024 bytes of every codec 7, 17 and 25 block of the corpus: 26 blocks of model 1, model 4, the
  image model and CMP. Blocks without a transform are compared with the original. The others are compared with
  the SHA-256 digests in `tests/vectors/cm/prefixes.json`.

`make check-cm-reference` decodes every corpus stream whole and checks it against the original through the transform
inverses (about 20 minutes). It passed at the commit that added this section.

The 0.0.2 encoder writes models 1 and 4 only. Models 2 and 3, the tuned headers and the legacy image tables come from
older encoders, so only the vectors cover them. Against the 0.0.2 C decoders, 6,000 mutated streams were decoded
identically, comparing acceptance, refusal and every output byte. The mutations included header fields, coded bytes,
truncation, extension and wrong lengths.

## 25. kmp3 (codec 56): MPEG audio Layer III recoding

A block whose bytes hold MPEG-1, MPEG-2 or MPEG-2.5 Layer III frames, coded so that the decoder rebuilds the exact
Huffman bitstream (`src/codecs/mp3.c`). The plan prefix is 0, 0, 0, 0 and the block's `tflag` is 0. The encoder decodes
every block it writes this way and compares it with the input; a block that does not come back is coded normally.
Written at ultra only. It is a block codec only: a graph leaf (7.4) that names codec 56 must be refused. All arithmetic
is on integers; `>>` of a negative number is an arithmetic shift (floor), and `/` and `mod` act on non-negative
numbers only. `tests/kmp3_reference.py` is the independent decoder; it decodes the frames `tests/v12/codecs/kmp3/k3-*`
(section 25.7).

### 25.1 Stream

```
kmp3 := version u8 (1) | raw coder u8 (0 stored, 24 KLZMA) | 0 u16 | cl u32 | rn u32 | rzn u32 | ctrl (cl bytes) |
        raw (rzn bytes) | coded bytes (the rest)
ctrl := varint runs | runs x (varint gap, varint frames, varint free) | varint tail
```

- `len` is the payload's length (the block's codec bytes) and `n` the block's raw length. Varints are as in section 14.1
  (7 bits per byte, low first, at most 63 bits).
- `raw` holds `rn` bytes: stored (`rzn = rn`), or a KLZMA stream (section 21) of `rn` bytes. The steps below take them
  in order, each the next bytes.
- `free` is 0, or a free-format run's frame length without its padding byte.

Refuse when:
- the payload is shorter than 16 bytes;
- `version ≠ 1`, the raw coder is not 0 or 24, or bytes 2-3 are not 0;
- `cl > len − 16`, `rzn > len − 16 − cl`, `rn > n`, or (stored) `rzn ≠ rn`;
- the KLZMA stream does not decode to `rn` bytes;
- `runs > n`, or a varint is cut;
- for a run, with `pos` the output length so far: `gap > n − pos`, `gap` exceeds the raw bytes left, `frames = 0`,
  `frames > (n − pos − gap) / 48` or `free > 65536`;
- at the end: `tail ≠ n − pos`, `tail` is not the number of raw bytes left, or the control stream is not used up.

The output is, per run, `gap` raw bytes and then the run's frames (25.4); after the last run, `tail` raw bytes. The
model (25.3) is created once per block and carries over from run to run.

### 25.2 Frames

**Header.** Read the four header bytes `h` as a big-endian `b`. It is a Layer III header when:
- `b >> 21 = 0x7FF`;
- the version `ver = (b >> 19) & 3 ≠ 1`;
- the layer `(b >> 17) & 3 = 1`;
- the bitrate index `bri = (b >> 12) & 15 ≠ 15`;
- the rate index `sri = (b >> 10) & 3 ≠ 3`.

Then:
- `lsf = (ver ≠ 3)`, `prot = 1 − ((b >> 16) & 1)`, `mode = (b >> 6) & 3`, `mxt = (b >> 4) & 3`, `pad = (b >> 9) & 1`.
- `nch = 1` when `mode = 3`, else 2. `ngr = 1` when `lsf`, else 2.
- `sr9 = sri + (0 when ver = 3, 3 when ver = 2, 6 when ver = 0)`. It indexes the rates 44100, 48000, 32000, 22050,
  24000, 16000, 11025, 12000 and 8000.
- `silen`, the side information bytes: 17 / 32 for MPEG-1 mono / stereo, 9 / 17 for lsf mono / stereo.
- `len = ⌊(lsf ? 72 : 144) · kbps · 1000 / rate⌋ + pad`. `kbps` is indexed by `bri` in
  `0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320` (MPEG-1) or
  `0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160` (lsf).
- When `bri = 0` (free format), `len = free + pad`. Such a header is not usable when `free = 0`.
- No header is usable when `len < 48` or `len < 4 + 2·prot + silen`.
- `plen = len − 4 − 2·prot − silen` is the payload after the side information.

A frame is: `h`, the CRC (2 bytes, big-endian, when `prot`), the side information, and `plen` payload bytes.

**Side information.** Fields are read MSB first; widths are in bits.
1. `mdb`: 9 (MPEG-1) or 8 (lsf).
2. `priv`: 5 / 3 (MPEG-1 mono / stereo), 1 / 2 (lsf mono / stereo).
3. `scfsi[c]`: 4 per channel, MPEG-1 only.
4. Then per granule `g < ngr` and channel `c < nch`:
   - `p23` (12), `bv` (9), `gg` (8), `sfc` (4 MPEG-1, 9 lsf), `ws` (1);
   - if `ws`: `bt` (2), `mx` (1), `ts[0]` and `ts[1]` (5 each), `sbg[0..2]` (3 each);
   - otherwise: `ts[0..2]` (5 each), `r0` (4), `r1` (3);
   - `pre` (1, MPEG-1 only), `sfs` (1), `c1` (1).

Fields a frame does not carry are 0.

**CRC.** CRC-16, polynomial 0x8005, start 0xFFFF, MSB first, over header bytes 2-3 and the side information bytes.

**Runs.**
- Inside a run, every frame's header has the same byte 1, the same bits 2-3 of byte 2 (rate) and the same free-format
  state (`bri = 0` or not) as the run's first frame. Refuse otherwise.
- Frame `k`'s payload sits at offset `P_k` (the sum of the earlier payload lengths) of the run's reservoir `R`, which
  is the payloads concatenated.
- Refuse when `P_k > n`, when `plen > n − P_k`, or when the frames would end past `n`.

**Writing a run.** Once all the run's frames are decoded (25.4), write each frame in order:
1. `h`;
2. the CRC, when `prot`: the CRC of the written side information when `crcok`, else the coded value;
3. the side information;
4. the next `plen` bytes of `R`.

### 25.3 Model

**Range decoder, squash and stretch:** as in section 23.2. The coded bytes are the range decoder's input. Its first 4
bytes are read without counting an overrun. Probabilities are 12-bit, of a 1. Refuse the block when the overrun count
exceeds 8 after a frame.

**Hash.** On 32-bit values, with products modulo 2^32, `H2(a, b)` is:
1. `h = (a ⊕ 0x5bd1e995)·0x9E3779B1`;
2. `h ⊕= h >> 15`;
3. `h = (h ⊕ b)·0x85EBCA77`;
4. `h ⊕= h >> 13`.

`H3(a, b, c) = H2(H2(a, b), c)` and `H4(a, b, c, d) = H2(H3(a, b, c), d)`. No negative number ever reaches a hash.

**State.**
- `T`: `2^hb` 32-bit slots, each `q << 16 | m`, starting with `q = 32768`, `m = 0`. `hb` is the smallest of 16..22
  with `2^hb ≥ 4n`, or 22 when none is.
- Two weight tables, `W1` and `W2`: 1024 sets of 12 signed 32-bit weights, all starting at 8192. A pending second set,
  `ms2 = −1`.
- An APM: 1024 rows of 33 16-bit values, `apm[r][j] = 16·squash((j − 16)·128)`.
- `rate[m] = max(⌊131072 / (2m + 3)⌋, 163)` for `m` in 0..1023.

**Coding a bit** under context hashes `h[0..k−1]` (`k ≤ 11`), weight set `ms` and APM row `ac`:
1. Slot `i` is `T[((h[i] + i·0x3C6EF372) mod 2^32) >> (32 − hb)]`. `st[i] = stretch[q_i >> 4]` (the slot's top 12
   bits), and `st[k] = 256`.
2. `w = W1[ms mod 1024]`. `pm1 = squash((Σ_{i≤k} w[i]·st[i]) >> 16)`, with a 64-bit sum.
3. If `ms2 ≥ 0`: `w2 = W2[ms2 mod 1024]`, `pm2 = squash((Σ w2[i]·st[i]) >> 16)`, and
   `pm = squash((Σ w[i]·st[i] + Σ w2[i]·st[i]) >> 17)`. Otherwise `pm = pm1`.
4. `s = stretch[pm] + 2048`, `lo = s >> 7`, `wt = s & 127`, `a = apm[ac mod 1024]`.
   `pa = (a[lo]·(128 − wt) + a[lo+1]·wt) >> 11`. `p = (2·pm + 2·pa) >> 2`, clamped to 1..4095.
5. Decode the bit `y` with `p`.
6. `w[i] += (st[i]·((y << 12) − pm1)) >> 12` for `i ≤ k`. If `ms2 ≥ 0`, also
   `w2[i] += (st[i]·((y << 12) − pm2)) >> 12`, then `ms2 = −1`. Weights wrap as signed 32-bit numbers.
7. For each slot, with `r = rate[min(m, 1023)]`: `q += ((65535 − q)·r) >> 16` when `y = 1`, else
   `q −= (q·r) >> 16`. Then `m += 1` while `m < 1023`.
8. With `tg = y << 16`: `a[lo] = (a[lo] + (((tg − a[lo])·(128 − wt)) >> 13)) mod 2^16`, then
   `a[lo+1] = (a[lo+1] + (((tg − a[lo+1])·wt) >> 13)) mod 2^16`.

`ms2` is set only just before a magnitude decision (25.5). Every other decision runs with `ms2 = −1`.

**Numbers.**
- `num(nbits, ha, hb, ms)`: start with `x = 1`. `nbits` times, decode a bit with hashes `H2(ha, x)` and `H2(hb, x)`,
  set `ms` and APM row `(x & 63) | 64`, then `x = 2x + bit`. The value is `x − 2^nbits`.
- `big(ctx)`:
  1. `k = 1`. While `k < 32` and the bit with hash `H2(ctx, k)`, set `180 + (k & 15)`, row `32 + k` is 1: `k += 1`.
  2. `x = 1`. For `b = k − 2` down to 0: decode a bit with hash `H3(ctx + 1, k, b < 4 ? x : b)`, set 196, row
     `256 + (b & 31)`, then `x = 2x + bit`.
  3. The value is `x − 1`.

**Carried state.** All of it is 0 at the start of the block.
- For the whole block: `ph` (the previous header, 4 bytes), `pgap` and `popq`.
- Per channel `c`, about the previous granule: `prev[c][576]` (its lines), `pex[c][576]` (its step exponents),
  `psf[c][40]` (its scale factors), `pg[c]` (its side information fields), and `pgg[c]`, `pq[c]`, `pend[c]`.

### 25.4 A frame

`E` is the end, in bytes of `R`, of the last decoded main data (0 at the start of a run). `P` is this frame's payload
offset.

1. **Header.** `h` starts as `ph`, and `same = 1`. For bit `j` = 0..31 (MSB of byte 0 first):
   - `pb` is bit `j` of `ph`;
   - decode with hashes `H4(0x900, j, pb, same)` and `H3(0x901, j, (h[j >> 3] >> (8 − (j & 7))) & 255)` (the bits of
     this byte already decoded), set `200 + (j & 31)`, row `(j & 31) | same << 5 | 128`;
   - store the bit in `h`, and `same &= (bit = pb)`.

   Then `ph = h`. Parse `h` (25.2) with the run's `free`; refuse when it is not usable.
2. **CRC.** If `prot`, `crcok` is a bit with hash `H2(0xA00, prot)`, set 170, row 252. If it is 0,
   `crc = num(16, 0xA01, 0xA02, 171)`.
3. **Opaque flag.** `opq` is a bit with hashes `0xA10` and `H2(0xA11, popq)`, set 172, row 253.
4. **Side information.** All fields start at 0. A field with id `d` and context value `v` is
   `num(width, H3(0x100 + d, g, c), H4(0x200 + d, c, v, opq), 2 + d)`. The fields come in this order:
   - `priv`: d 0, with `g = c = 0` and v 0;
   - MPEG-1: `scfsi[c]` for each channel: d 1, `g = 0`, v `pg[c].ws`;
   - then per `g` and `c`, with `q` the granule's fields and `pq = pg[c]`:
     - `p23` (d 2, v `pq.p23 >> 6`), only when `opq`;
     - `bv` (3, `pq.bv >> 2`), `gg` (4, `pq.gg`), `sfc` (5, `pq.sfc`), `ws` (6, `pq.ws`);
     - if `ws`: `bt` (7, `pq.bt`), `mx` (8, `pq.mx`), `ts[0]` (9, `pq.ts[0]`), `ts[1]` (10, `q.ts[0]`), then `sbg[i]`
       (11 + i, `i ? q.sbg[i−1] : pq.sbg[0]`);
     - otherwise: `ts[0]` (14, `pq.ts[0]`), `ts[1]` (15, `q.ts[0] << 5 | pq.ts[1]`), `ts[2]`
       (16, `q.ts[1] << 5 | pq.ts[2]`), `r0` (17, `pq.r0`), `r1` (18, `q.r0 << 3 | pq.r1`);
     - MPEG-1: `pre` (19, `pq.pre`); then `sfs` (20, `pq.sfs`) and `c1` (21, `pq.c1`).

   After each granule, `pg[c] = q`, with `pg[c].p23 = 0` when the frame is not opaque. Then `popq = opq`.
5. **Opaque frame.** `mdb = num(9, or 8 for lsf, H2(0xA20, lsf), 0xA21, 173)`, and `prev` is cleared for both
   channels. The frame is done: `E` is unchanged, and its payload bytes are raw bytes of `R` (taken in step 6 of a
   later frame, or in step 7).
6. **Decoded frame.** Refuse when a granule has `bv > 288`, or `ws = 1` with `bt = 0`.
   1. **The gap.** Decode a bit with hashes `0xA30` and `H2(0xA31, pgap)`, set 174, row 254. When it is 1,
      `gap = big(0xA32) + 1`; else `gap = 0`. `pgap` becomes that bit.
   2. The main data starts at `Sb = E + gap`. Refuse when `Sb > P` or `P − Sb ≥ 512` (256 for lsf). `mdb = P − Sb`.
   3. **The granules**, `g` then `c` (25.5). Each is written into `R` from bit `8·Sb` on, the bits limited to the end
      of this payload (`8·(P + plen)`). A granule's `p23` is the number of bits written. Refuse above 4095 bits, or
      past the end.
   4. **Pad bits.** `endb` is the bit after the last granule and `eB` the next byte boundary. Refuse when
      `eB > P + plen`. Each bit from `endb` up to `eB` is decoded with hash `H2(0xA40, bitpos & 7)`, set 176, row 255.
   5. The bytes `R[E .. Sb)` are the next raw bytes. Then `E = eB`.
7. **End of the run.** After its last frame, `R[E .. P_end)`, the rest of the reservoir, are the next raw bytes.

### 25.5 A granule

**Fixed tables** (ISO/IEC 11172-3 and 13818-3):
- `bsl[sr9][22]` and `bss[sr9][13]`: the long and short band widths per rate, as in FFmpeg's `band_size_long` and
  `band_size_short` (`k3_bsl` and `k3_bss` in `src/codecs/mp3.c`).
- `pretab` = 0 ×11, 1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0.
- The table map `TC[ts]` (the code table; 0 means no bits) = 0, 1, 2, 3, 0, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0, 13,
  14 ×8, 15 ×8. Tables 4 and 14 are read as table 0.
- The linbits `LB[ts]` = 0 ×16, 1, 2, 3, 4, 6, 8, 10, 13, 4, 5, 6, 7, 8, 9, 11, 13.
- Code tables 1-15, for pairs `x << 4 | y`, are listed in `src/codecs/mp3_tables.inc` as (length, symbol) in code
  order. Codes are given out in that order, each the next code of its length, starting from 0. This is a
  left-to-right walk of the code tree: with a 32-bit counter `u = 0`, an entry gets `u >> (32 − length)`, then
  `u += 2^(32 − length)`. `tmax[t]` is one more than the largest coordinate of table `t`.
- Count1 table A (16), for `vwxy` = 0..15: codes 1, 5, 4, 5, 6, 5, 4, 4, 7, 3, 6, 0, 7, 2, 3, 1 with lengths
  1, 4, 4, 5, 4, 6, 5, 6, 4, 5, 5, 6, 5, 6, 6, 6.
- Count1 table B (17): code `15 − vwxy`, 4 bits. Both count1 tables have `tmax = 2`.

**Scale factor layout.** This is a list of widths.
- MPEG-1 widths `s1, s2` come from `sfc` through the slen tables 0, 0, 0, 0, 3, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4 and
  0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 1, 2, 3, 2, 3.
  - Short blocks (`ws`, `bt = 2`): `s1` ×(17 if `mx`, else 18), then `s2` ×18.
  - Other blocks: groups of 6, 5, 5 and 5 positions, with widths `s1, s1, s2, s2`. In granule 1, a group whose
    `scfsi[c]` bit (`8 >> group`) is set is *copied* from granule 0.
- lsf uses the ISO 13818-3 partitions. Let `ti` = 2 (short and mixed), 1 (short) or 0, and `sf = sfc`.
  - Intensity-stereo right channel (`mxt & 1`, `c = 1`, `mode = 1`): `sf >>= 1`. Then:
    - `sf < 180`: `[sf/36, sf mod 36 / 6, sf mod 6]`, table 3;
    - `sf < 244`: `sf −= 180`, `[sf >> 4, (sf >> 2) & 3, sf & 3]`, table 4;
    - otherwise `sf −= 244`, `[sf/3, sf mod 3]`, table 5.
  - Otherwise:
    - `sf < 400`: `[(sf >> 4)/5, (sf >> 4) mod 5, (sf & 15) >> 2, sf & 3]`, table 0;
    - `sf < 500`: `sf −= 400`, `[(sf >> 2)/5, (sf >> 2) mod 5, sf & 3]`, table 1;
    - otherwise `sf −= 500`, `[sf/3, sf mod 3]`, table 2, and `pre = 1`.
  - Partition `k` has `nr[table][ti][k]` factors of width `slen[k]` (`k3_lsfn` in `src/codecs/mp3.c`).

**Regions.** `bv2 = 2·bv`.
- With `ws`, `r1 = 576` and `r0` is: 36 for short blocks (72 when `sr9 = 8`); for the other window types 36 when
  `sr9 ≤ 2`, 108 when `sr9 = 8`, else 54.
- Without `ws`: `r0 = Σ bsl[0..min(r0f, 21)]` and `r1 = Σ bsl[0..min(r0f + r1f + 2, 22) − 1]`, with `r0f` and `r1f`
  the fields.
- `e0 = min(r0, bv2)`, `e1 = max(min(r1, bv2), e0)`, `e2 = bv2`.

**Step exponents** `ex[576]` are a context only. `gain = gg − 210` and `sh = sfs + 1`.
- `le` = 22 for long blocks; for mixed short blocks 8 (`sr9 ≤ 2`) or 6; 0 for pure short blocks.
- Long bands `b < le` cover `bsl[b]` lines each, with value `gain − ((sf[b] (0 when b ≥ 21) + (pre ? pretab[b] : 0)) << sh)`.
- Short bands `b` run from `ss` (13 for long blocks, 3 for mixed, 0 for short) to 12, and within each band the windows
  `w` = 0..2, with `k` running on from `le`. Each covers `bss[b]` lines, with value
  `gain − (sbg[w] << 3) − ((k < 39 ? sf[k] : 0) << sh)`.
- The remaining lines get `gain`.

**Coding.** Definitions:
- `q` is the granule's fields and `pv = prev[c]`.
- `oc = prev[0]` when `c = 1`; it then holds this granule's channel 0. Otherwise there is no `oc`.
- `qz(x)` = `x` for `x < 3`, then 3 (< 5), 4 (< 8), 5 (< 14), 6 (< 24), else 7.
- `lg(x)` is 16·log2 as `k3_lg`. `lg(0) = −16`. For `1 ≤ x < 1024`, with `l = ⌊log2 x⌋`,
  `lg(x) = 16l + ⌊(16(x − 2^l) + ⌊2^l / 2⌋) / 2^l⌋`. Above 1024, halve `x` and add 16 per halving.

1. **Scale factors.** `sf` starts at 0. For each position `i` of the layout that has a width `w > 0` and is not copied:
   `sf[i] = num(w, H4(0x300, w, i, psf[c][i]), H4(0x301, w, i, i ? sf[i−1] : 99), 30 + (i & 7))`. Copied positions are
   still 0 at that point. Afterwards, copied positions take `psf[c][i]`. Then compute `ex`.
2. **Block and gain classes.** `bt'` = 0 (no `ws`), 1 (`bt ≠ 2`), 2 (short) or 3 (short, mixed). With
   `ggd = gg − pgg[c]`: `ggq` = 0 (< −6), 1 (< −2), 2 (< 0), 3 (= 0), 4 (≤ 2), 5 (≤ 6), else 6.
3. **Lines.** `i` runs from 0 through the regions:
   - `r` = 0, 1 and 2 are the big values, up to `e_r`, with `t = TC[ts[r]]`, `lb = LB[ts[r]]` and `tm = tmax[t]`.
     A region with `t = 0` is all zeros.
   - `r = 3` is the quadruples, up to 576, with `tm = 2` and `lb = 0`.

   `band` starts at 0, with end `bsl[0]`, and advances (to at most 21) while `i ≥` its end.

   **Quadruple count.** In region 3, at each `i` with `(i − e2) mod 4 = 0`:
   - If `i + 4 > 576`, the region ends.
   - Otherwise let `nz` = 1 if any of the 4 previous lines is nonzero (1 when `i < 4`), `pe = pend[c] − i`, and
     `pq` = 0 (≤ −8), 1 (< 0), 2 (= 0), 3 (< 8), 4 (< 32), else 5.
   - Decode a bit with hashes `H4(0x400, nz, pq, c1)`, `H3(0x401, qz(Σ|pv[i..i+3]|), nz)` and `H3(0x402, i >> 4, nz)`,
     set `40 + nz`, row `200 + pq`. A 0 ends the region.

   `nq` is the number of quadruples when the region ends, including when it reaches 576.

   **Per-line values.** Values out of range, or with no `oc`, are 0.
   - `A = |l[i−1]|`, `B = |l[i−2]|`, `P = |pv[i]|`, `Pn = |pv[i−1]| + |pv[i+1]|`, `O = |oc[i]|`.
   - `pos` = `i` (< 8), `8 + i/8` (< 64), `16 + i/32` (< 256), else `24 + i/64`.
   - `cap = 16` when `lb`, else `tm − 1`.
   - `dend = (e2 − i) >> 1`. `dq` = 15 when `dend < 0`, `dend` when `dend < 8`, else `8 + qz(dend >> 3)`.
   - `run8 = Σ_{j=1..min(8,i)} |l[i−j]|` and `prun8 = Σ_{j=−3..4} |pv[i+j]|` (positions in range).
   - `dex = pex[c][i] − ex[i]`, clamped to ±80.
   - `lp = lg(2P + (Pn >> 1)) + 3·dex − 16` when `P + (Pn >> 1) > 0`, else −64.
   - `ln = lg(2A + B) − 16` when `A + B > 0`, else −64.
   - `lq` from `lp`, and `lnq` from `ln`: 0 when below −24, 13 when above 72, else `(x + 32) >> 3`.
   - `o' = qz(O) + 1` when there is an `oc`, else 0. `r3 = (r = 3)`.

   **Magnitude `a`.** Start with `k = 0`. While `k < cap`:
   1. `kk = min(k, 15)`. Set `ms2 = 64·kk + (63 if r3, else 2·band + (bt' = 2))`.
   2. Decode a bit with these 11 hashes:
      - `H4(0x500+kk, qz(A), qz(B), r3)`
      - `H4(0x510+kk, qz(P), qz(Pn), bt')`
      - `H4(0x520+kk, qz(A), qz(P), o')`
      - `H4(0x530+kk, band, ts[r < 3 ? r : 0] | r << 5, c)`
      - `H4(0x540+kk, qz(A+B+P), ggq, bt')`
      - `H4(0x550+kk, pos, qz((A+B+1) >> 1), tm)`
      - `H3(0x560+kk, qz(A+B+P+Pn+O), gg >> 2)`
      - `H4(0x570+kk, lq, qz(A), r3)`
      - `H4(0x580+kk, lq, lnq, o')`
      - `H4(0x590+kk, qz(A), dq, r3)`
      - `H4(0x5A0+kk, lg(run8+1) >> 2, lg(prun8+1) >> 2, qz(A))`

      with set `512 + 16·min(kk, 7) + lq` and row `512 + 16·kk + lnq`.
   3. A 0 stops; otherwise `k += 1`.

   Then `a = k`.

   **Escape**, when `lb` and `a = 16`:
   1. The bit length: `nb = 1`. While `nb < lb` and the bit with hashes `H3(0x600, nb, lb)`, `H3(0x601, nb, lg(A+1) >> 3)`,
      `H3(0x602, nb, lq)` and `H4(0x603, nb, lg(P+1) >> 3, lg(B+1) >> 3)`, set `100 + nb`, row `210 + nb`, is 1:
      `nb += 1`.
   2. `x = 1`. For `b = nb − 2` down to 0, decode a bit with hashes `H3(0x610, nb, b)`, `H4(0x611, nb, b, x)` and
      `H4(0x612, nb, b, lg(A+P+1) >> 2)`, set `120 + b`, row `230 + b`, then `x = 2x + bit`.
   3. `a = 15 + x`.

   **Sign**, when `a > 0`: with `ps = sign(l[i−1]) + 1` (1 when `i = 0`) and `pps = sign(pv[i]) + 1`, decode a bit with
   hashes `H3(0x700, ps, pos)` and `H3(0x701, pps, oc ? sign(oc[i]) + 1 : 3)`, set `140 + ps`, row `300 + pps`. A 1
   means negative.

   The lines after the last quadruple are 0.
4. **Stuffing**, the bits after the coded lines inside `p23`. Decode a bit with hashes `H2(0x800, c)` and
   `H2(0x801, pq[c] = 0)`, set 150, row 250. When it is 1, `st = num(12, H2(0x802, c), 0x803, 151) + 1` bits follow.
   Each is decoded with hashes `H3(0x804, min(j, 16), u & 255)` and `H2(0x805, u & 1)`, set 152, row 251, where `u` is
   the bits so far (MSB first).
5. **Update.** `pend[c] = e2 + 4·nq`, `pq[c] = nq`, `pgg[c] = gg`, `psf[c] = sf` (all 40), `prev[c] = l`,
   `pex[c] = ex`.

**Writing the granule bits**, in this order:
1. The scale factors, in layout order. Copied positions and width 0 write nothing.
2. Each pair of big values, in the regions with `t > 0`. Let `cx = min(|x|, 15)` when `lb` (else `cx = |x|`), and
   `cy` likewise. Refuse when `cx ≥ tm`, `cy ≥ tm`, or the pair has no code. Write:
   - the code of `cx << 4 | cy`;
   - `|x| − 15` in `lb` bits, when `lb` and `cx = 15` (refuse when it does not fit);
   - the sign of `x`, when `x ≠ 0`;
   - the same two items for `y`.
3. `nq` quadruples. Refuse a value outside −1..1, or a quadruple past line 576. Write the count1 code of `vwxy`
   (table 16 + `c1`), then the signs of the nonzero values.
4. The stuffing bits.

### 25.6 What the encoder does (not needed to decode)

- **Runs.** The encoder finds runs: two or more chained frames of one stream, or one frame that fills the block. A
  frame shorter than 48 bytes never starts a run.
- **Decoded or opaque.** A frame is decoded when its main data lies inside `R`, starts at or after the previous decoded
  main data, fits `p23` and parses cleanly. Other frames are opaque.
- **Raw bytes** are coded by KLZMA when that is smaller.
- **Verification.** A block is written as kmp3 only when it decodes back exactly.
- **Gate.** Before any trial encode, ultra reads the frame headers of each block. A run is gated when, over its first
  64 frames, no frame after the first uses the bit reservoir (`main_data_begin` is 0), or its first frame is mono at
  22.05 kHz or less, or it is CRC-protected. Ultra does not try kmp3 on a block when gated runs hold more than half of
  the block's frame bytes; the block is then coded exactly as without kmp3. On the MP3 lane corpus these rules caught
  all 8 files where kmp3 misses the bar below, and 1 of the 61 where it passes (0.18% of kmp3's gain).
- **Ultra.** Otherwise the block is first coded by kmp3. When that payload is at most 90% of a quick stock reference
  (R_LZH level 3), the other ultra coders are not tried (stock ultra was never below 92.8% of the reference on the MP3
  lane corpus). Otherwise the kmp3 payload is dropped and the block is coded exactly as without kmp3.
- **Blocks.** Ultra tries kmp3 when the first 256 KiB hold chained frames. An input of at most 8 MiB keeps ultra's block
  size (one block). A larger input takes kmp3 only when chained frames cover at least 7/8 of it and kmp3 passes the bar
  above on the first MiB of its first 8 MiB stretch that passes the gate. It is then cut into 8 MiB blocks (one thread
  each), each gated on its own headers (MP3 files joined into one input take kmp3 where their own frames allow);
  otherwise it is coded as without kmp3, in ultra's own blocks. A block that does not take kmp3 is therefore coded as
  without kmp3.

### 25.7 Test coverage

`tests/v12/codecs/kmp3/` holds three kmp3 frames. The `claude/mp3-recode` build wrote them before 0.0.3 (`frames.json`
names it), from small synthetic MP3s: tones and noise encoded by libmp3lame. Later encoders need not write them
again: the gate sends k3-edge (CRC) and k3-mono-lsf (mono at 11025 Hz) to stock ultra, and k3-st-vbr keeps the same
kmp3 block under ultra's block size in the header. The frames stay valid and are decoded by every check.
- `k3-st-vbr.mp3`: MPEG-1 joint stereo VBR with an ID3v2 tag and a Xing frame. It has long, start, stop and short
  blocks, scfsi, escape tables, count1 tables A and B, stuffing bits and reservoir gaps.
- `k3-mono-lsf.mp3`: MPEG-2.5 (11025 Hz) mono, with lsf scale factors.
- `k3-edge.mp3`: MPEG-1 mono, free format and CRC-protected, with one frame carrying a wrong CRC. Half its frames are
  opaque. Junk sits between frames, and APEv2 and ID3v1 tags follow the last frame.

The corpus does not cover mixed blocks or intensity stereo, because no encoder at hand writes them.

## 26. kjpg (codec 52)

A kjpg block holds a JPEG file (or the bytes of a PDF `DCTDecode` stream): the decoder gives back the block's `raw_len`
bytes exactly. The 0.0.3 encoder writes it at ultra for a block that starts with `FF D8 FF` and whose headers define a
restart interval (`DRI` before the first scan) and quantisation tables that are not all ones, when the block is covered (26.12), the encoder would not store it at
once as compressed content, a fast LZ pass over the block saves less than 5%, and the kjpg stream is at most 78% of
that pass's output (so smaller than the block coded the general way would be, which is then not tried). Under an
explicit memory limit the block's working set (below) must also fit the limit. Any other
block is coded as if the codec did not exist. The gate and these tests are the encoder's (it is where the codec
passed the speed and memory rules of ultra); a decoder accepts a kjpg block for any JPEG file. The block has no transform
(tflag 0). 52 is a block codec only: a graph leaf (section 8) that names it must be refused. 0.0.1 and 0.0.2 decoders
refuse the id.

The codec working set of a kjpg block (section 11), which the reference encoder counts on top of the block's buffer
floor when it writes `memd`, is that of its largest part: `132 × nblocks + nmeta + 11873640` bytes (26.1 for the two
fields). It follows the picture's blocks, not the bytes of the block.

All arithmetic is on integers, so the bytes do not depend on the platform, the compiler or the thread count. `>>` on a
negative value is an arithmetic shift (it rounds toward minus infinity). "Divide" means C division, which truncates
toward zero; `rdiv(a, b)` (b > 0) is division rounded to the nearest integer, halves away from zero:
`(a + b/2) / b` for `a ≥ 0` and `−((−a + b/2) / b)` otherwise. `clamp(v, lo, hi)` limits `v` to `lo..hi`.
`tests/kjpg_reference.py` is the independent decoder, written from this section.

### 26.1 Layout

```
kjpg := part+
part := version u8 (1) | flags u8 | nmeta v | nscan v | nblocks v | [stop v] | [raw v | coded v] | coded bytes
```

`v` is a LEB128 varint (7 bits per byte, low group first, at most 9 bytes). Flags: bit 0 is the value of the pad bits
that end each entropy-coded segment; bit 1: the last coded scan stops early, after `stop` MCUs (`stop` is present);
bit 2: another part follows, and `raw` (the bytes of the file this part gives back) and `coded` (the bytes of its
coded data) are present. Bits 3-7 must be 0. The last part covers the rest of the block and of the stream. A file that
holds several images one after the other is one part per image. Each part is decoded on its own: all of the state
below starts afresh.

A decoder must refuse a part when: `version` is not 1; `nscan` is 0, or `nscan` or `stop` is 2^32 − 1 or more; `nmeta` is less than 4 or more than the part's
file bytes; `nblocks` is 0, more than `2 × file bytes + 65536` or more than 2^24; `raw` or `coded` reach the end of the
block or of the stream or pass it (a part that is followed by another is strictly smaller than what is left); the
frame the metadata describes has a block count other than `nblocks`; a value that cannot occur is decoded; or the bytes
produced are not exactly the part's file bytes.

The frame's block count is known once the metadata is decoded, as far as its first scan header (26.3). A decoder
must compare it with `nblocks` then, before it allocates anything whose size follows the frame: the working set a
frame header declares (above) is computed from `nblocks`, and a part whose metadata describes a larger picture than
its header says must not get the memory of that picture.

The parts of one stream together are bounded as one part is. With `n` the file bytes of the whole stream (the block),
a decoder must refuse the stream when it has more than `16 + n / 4096` parts (integer division), when the `nblocks`
of its parts sum to more than `2 × n + 65536`, or when the MCU counts of the scans of its parts (26.3) sum to more than
`64 × n + 2^20`. Each part is decoded with tables of its own and may be a few bytes long, and the per-part bounds
allow each a fixed 65536 blocks and 2^20 MCUs, so without these a stream of many small parts could cost a decoder far
more time than its size suggests. An encoder that reaches one of them stops cutting: the bytes after the picture of
its last part are carried in that part as they are.

### 26.2 What the coded bytes hold

One binary range coder (26.7) codes, in order:

1. **The metadata**, `nmeta` bytes (26.4): every byte of the file that is not entropy-coded data of one of the first
   `nscan` scans. That is the marker segments (tables, frame and scan headers, application segments), and everything
   after the point where the coded scans end: the end marker, trailing bytes, or the rest of a truncated or damaged
   file.
2. **The quantised DCT coefficients** of the frame the metadata describes (26.8 to 26.10): component by component in
   frame order, blocks in raster order over the component's padded block grid. Per block, the 63 AC coefficients in
   zigzag order, then the DC as a residual against a prediction.

The file is then rebuilt from the two (26.11).

### 26.3 The frame, read from the metadata

The metadata must be at least 4 bytes and start with `FF D8`. The decoder reads marker segments from byte 2 until it
has seen `nscan` scan headers. At position `p`: reading stops when fewer than 4 bytes are left or byte `p` is not
`FF`; when byte `p + 1` is `FF` (a fill byte), `p` moves on by one; reading stops at the markers `D8`, `D9`, `D0`-`D7`,
`00` and `01`; otherwise the two bytes after the marker are the segment length `L` (big-endian, counting itself), and
reading stops when `L < 2` or the segment passes the end of the metadata. Refuse when reading stops before `nscan`
scan headers were seen. Segments are handled by marker:

- `DB` (DQT): zero or more tables, each `Pq Tq` in one byte (`Pq` 0 or 1, `Tq` 0-3) and 64 values of 1 or 2 bytes
  (big-endian), in zigzag order. Refuse a table that does not fit or has other `Pq`/`Tq`.
- `C4` (DHT): zero or more tables, each `Tc Th` in one byte (`Tc` 0 or 1, `Th` 0-3), 16 counts and the symbols; refuse
  other `Tc`/`Th`, more than 256 symbols, or a table that does not fit. Codes are assigned in the canonical way of ITU T.81 Annex C;
  refuse when the codes of some length do not fit in that length. A symbol listed twice keeps its first code.
- `DD` (DRI): the restart interval `Ri`, 2 bytes; refuse a payload of another length.
- `C0`, `C1`, `C2` (SOF): refuse a second one, a sample precision other than 8, a zero width `X` or height `Y`, a
  component count `Nc` outside 1-4, a payload other than `6 + 3 × Nc` bytes, a sampling factor outside 1-4, a
  quantisation table number above 3, or two components with one id. With `hmax` and `vmax` the largest factors, the
  frame is `mcux = ceil(X / (8 × hmax))` by `mcuy = ceil(Y / (8 × vmax))` MCUs. Component `c` has a padded grid of
  `bw = mcux × h` by `bh = mcuy × v` blocks, and `nbw = ceil(ceil(X × h / hmax) / 8)` by
  `nbh = ceil(ceil(Y × v / vmax) / 8)` blocks that scans of this component alone code. The frame's block count is
  the sum of `bw × bh`; refuse when it is more than `2 × file bytes + 65536` or 2^24.
- `DA` (SOS, a scan header): refuse before the frame header; `Ns` outside 1-4 or a payload other than `4 + 2 × Ns`
  bytes; a component id not in the frame or named twice; a table number above 3. In a sequential frame (`C0`, `C1`):
  refuse unless `Ss = 0`, `Se = 63`, `Ah = Al = 0` and the DC and AC tables of every scan component are defined. In a
  progressive frame (`C2`): refuse unless `Ss ≤ Se ≤ 63` and `Ah, Al ≤ 13`; with `Ss = 0` refuse unless `Se = 0`, and,
  when `Ah = 0`, unless each component's DC table is defined; with `Ss > 0` refuse unless `Ns = 1` and the AC table is
  defined. The scan has `nbw × nbh` MCUs of one block when `Ns = 1`, else `mcux × mcuy` MCUs. Refuse when the MCU
  counts of the scans read so far add up to more than `64 × file bytes + 2^20`.
- `C3`, `C5`-`C7`, `C8`-`CB`, `CD`-`CF` (other frame types), `CC` (arithmetic conditioning), `DC` (DNL), `DE`, `DF`:
  refuse.
- Every other segment is skipped.

Here "file bytes" is the part's (`raw`, or what is left of the block for the last part). The coefficients are coded
with the quantisation tables in force at the first scan header (`q[k]`, `k` the zigzag index, for each component's
table; a table never defined is all zeros).

### 26.4 Metadata

A byte is coded most significant bit first, as a walk down a binary tree: `node` starts at 1 and becomes
`2 × node + bit`. With `c1`, `c2` and `c3` the last one, two and three bytes before it (as numbers, the newest byte
lowest; bytes before the start are 0) and

```
hmix(a, b) = h xor (h >> 15),  h = (a × 0x9E3779B1 + b × 0x85EBCA6B) mod 2^32
```

each bit is coded by the mixer (26.7) under three counters:

- table `h1` (65536 counters), index `c1 × 256 + node`;
- table `h2` (2^18 counters), index `hmix(c2, node) mod 2^18`;
- table `h3` (2^18 counters), index `hmix(c3 + 2^24, node) mod 2^18`.

The six inputs use the weights `hw[4 × node .. 4 × node + 5]` and the bias `hw[4 × node + 6]` of one array `hw` of 1028
cells: neighbouring nodes share three cells. This is the format; a decoder that gives each node seven cells of its own
does not decode the stream. No second weight set and no map are used.

**Priming.** Before the part's metadata, the three counter tables are trained on a fixed header of 623 bytes
(`src/codecs/kjpg_prime.inc`, normative data: a JPEG header with common tables): for each of its bytes in order, with
the history starting at 0, every counter that the eight bits would be coded under is updated with the bit (26.6).
Nothing is read from the stream and `hw` is not touched. The history is then set back to 0 for the first metadata
byte.

### 26.5 Fixed tables

- `ZZ[k]`: the natural position (row × 8 + column) of zigzag index `k`, as in ITU T.81 Figure A.6. `IZ` is its inverse.
- `B[v][x] = round(4096 × c(v) × cos((2x + 1) × v × π / 16))` with `c(0) = 1/√2`, `c(v) = 1`. The eight rows:

```
 2896  2896  2896  2896  2896  2896  2896  2896
 4017  3406  2276   799  −799 −2276 −3406 −4017
 3784  1567 −1567 −3784 −3784 −1567  1567  3784
 3406  −799 −4017 −2276  2276  4017   799 −3406
 2896 −2896 −2896  2896  2896 −2896 −2896  2896
 2276 −4017   799  3406 −3406  −799  4017 −2276
 1567 −3784  3784 −1567 −1567  3784 −3784  1567
  799 −2276  3406 −4017  4017 −3406  2276  −799
```

- `SQ[0..4095]`, the logistic function on the domain −2048..2047 in 12 bits, from the 33 points

```
T = 1 2 3 6 10 16 27 45 73 120 194 310 488 747 1101 1546 2047 2549 2994 3348 3607 3785 3901 3975 4024 4050 4068 4079
    4085 4089 4092 4093 4094
```

  With `d = i − 2048`, `w = d mod 128` (0..127) and `j = floor(d / 128) + 16`:
  `SQ[i] = (T[j] × (128 − w) + T[j+1] × w + 64) >> 7`.
- `ST[0..4095]`, its inverse: `ST[p]` is the smallest `x` in −2047..2047 with `SQ[x + 2048] ≥ p`, and 2047 when there
  is none.
- `DT[n] = 131072 / (2n + 3)` for `n` = 0..255.
- The buckets, for `m ≥ 0`:
  - `bk(m, cap)`: `m` when `m < 4`; otherwise, with `l` the bit length of `m`, `2l − 2` plus the bit of `m` below its
    top bit; never more than `cap`. (4-5 → 4, 6-7 → 5, 8-11 → 6, 12-15 → 7, ...)
  - `b8(m)`: 0 for 0, otherwise the bit length of `m − 1` plus 1, never more than 7. (1 → 1, 2 → 2, 3-4 → 3, 5-8 → 4, ...)
  - `sgn(v)`: 0 for zero, 1 for positive, 2 for negative.
  - `sbk(v)`: 0 for zero, `bk(v, 16)` for positive `v`, `16 + bk(−v, 16)` for negative `v`.

### 26.6 Counters

A counter holds two probabilities of a 1 in 1/65536, `p` (slow) and `f` (fast), both 32768 at the start, and a count
`n`, 0 at the start. After a bit, with `t` = 65535 for a 1 and 0 for a 0:

```
p += ((t − p) × DT[n]) >> 16;   if n < 250: n += 1;   f += (t − f) >> 4
```

The counter tables, with their dimensions (the index lists below give one index per dimension, in this order):

| Use | Tables |
|---|---|
| metadata | `h1` 65536; `h2`, `h3` 2^18 |
| AC "more" flag | `zm0` 2×64×12×8; `zm1` 2×64×8×8; `zm2` 2×64×12; `zm3` 3×64×8; `zm4` 2×64×65 |
| AC magnitude | `z0` 2×64×12×12×12; `z1` 2×64×8×8×12; `z2` 2×64×8×6×12; `z3` 2×64×8×8×12; `z4` 2×12×4×8×12; `z5` 2×64×12×12; `z6` 3×64×12; `z7`, `z8` 2×64×33×4×12; `z9` 2×64×16×3×12; `z10` 2×64×32×4×12 |
| AC magnitude bits | `zma` 2×64×16×16 |
| AC sign | `zs0`, `zs1` 2×64×33×4; `zs2` 2×64×3×3×3; `zsg` 2×64×3×3×6 |
| DC | `d0` 2×20×18; `d1` 2×12×12×18; `d2` 2×12×6×18; `d3` 3×12×18; `d4` 2×33×18; `dma` 2×18×18; `dsg` 2×33×3 |

The last dimension of the AC magnitude tables (12) and of `d0`-`d4` (18) is the step of the magnitude code, written
`node` below.

### 26.7 Coding a bit

**Range decoder.** `x1 = 0`, `x2 = 2^32 − 1`, and `x` is the first four coded bytes, big-endian. To decode a bit with
the 12-bit probability `P` of a 1: `xm = x1 + ((x2 − x1) >> 12) × P`; the bit is 1 when `x ≤ xm`; then `x2 = xm` for a
1 and `x1 = xm + 1` for a 0. While the top bytes of `x1` and `x2` are equal: `x1 = x1 << 8`, `x2 = (x2 << 8) | 255`,
`x = (x << 8) | next byte` (all mod 2^32). Bytes past the end of the part's coded data read as 0. Refuse the part when, at the end of a block row of a component
(26.8), more than 8 such bytes have been read since the first four (those read for the metadata count).

**One counter.** `P = clamp(p >> 4, 1, 4094)`; decode; update the counter.

**Mixer.** A bit under counters `c_1..c_m` has `2m` inputs: `s[2i−2] = ST[p_i >> 4]`, `s[2i−1] = ST[f_i >> 4]`. A
weight set is `2m` weights and a bias, all 0 at the start (a weight `w` stands for `w + 8000`):

```
dot = bias × 256 + Σ (w[i] + 8000) × s[i]          d = clamp(dot >> 16, −2047, 2047)          p1 = SQ[d + 2048]
```

With a second weight set, `d2` and `p2` come from it in the same way, and `d = (d + d2) >> 1`. The mixed probability
is `P = SQ[d + 2048]`. With a map (33 values, starting at `16 × SQ[128 × j]` for `j` = 0..31 and `16 × SQ[4095]` for
`j` = 32): `x = d + 2048`, `j = x >> 7`, `w = x & 127`, and

```
P = (P + ((map[j] × (128 − w) + map[j+1] × w) >> 11) + 1) >> 1
```

The bit is decoded with `clamp(P, 1, 4094)`. Then, with `err = ((bit << 12) − p1) × 12`:

```
w[i] += (s[i] × err + 16384) >> 15          bias += (256 × err + 16384) >> 15
```

and the same for the second set with `p2` in place of `p1`; every counter is updated (26.6); and with a map and
`t` = 65535 for a 1, 0 for a 0: `map[j] += (t − map[j]) >> 6` and `map[j+1] += (t − map[j+1]) >> 6` (`j` as above).

The weight sets and maps, each all 0 (maps: the start values) at the start of a part:

| Use | Weight set | Second set | Map |
|---|---|---|---|
| metadata | cells of `hw` (26.4) | none | none |
| AC "more" flag | `zmw[cls][k]` | `zmw2[cls][bk(sofar, 11)]` | none |
| AC magnitude | `zw[cls][m1][node]` | `zw2[cls][k][node]` | `zap[cls][k][node]` |
| AC sign | `zsw[cls][k]` | none | none |
| DC | `dw[cls][ub][node]` | none | `dap[cls][node]` |

### 26.8 Blocks and their neighbours

Components are coded in frame order; component number `ci` (from 0) has `cls = min(ci, 1)` and `c3 = min(ci, 2)`. The
blocks of a component are coded row by row over its padded grid (`bw × bh`). Each block is 64 quantised coefficients
`z[0..63]` in zigzag order (`z[0]` the DC). For the block at column `bx`, row `by`:

- `A` is the block above (when `by > 0`), `L` the block to the left (when `bx > 0`), `AL` the block above left (when
  both exist), `AR` the block above right (when `A` exists and `bx + 1 < bw`).
- `X`, for `ci > 0`, is the block of component `ci − 1` at column `min(bx × h' / h, bw' − 1)` and row
  `min(by × v' / v, bh' − 1)`, where the primed values are that component's.
- `nA`, `nL`: the number of non-zero AC coefficients of `A` and `L`. `navg` is `(nA + nL + 1) / 2` when both exist,
  the one that exists otherwise, and 64 when neither does.
- `cA[k]`, `cL[k]`, `cX[k]`: the number of non-zero coefficients of `A`, `L`, `X` at zigzag indexes `k..63` (0 for a
  missing block).
- `rA`, `rL`, `rX`: the DC residual (26.10) of `A`, `L`, `X` (0 for a missing block).
- The dequantised form of a block: `F[ZZ[k]] = clamp(z[k] × q[k], −2^20, 2^20)`, an 8×8 array `F[v × 8 + u]` (row
  frequency `v`, column frequency `u`), with the component's table `q`.

### 26.9 AC coefficients

**Edge sums.** With `e(0) = 2896`, `e(w) = 4096` for even `w > 0` and `−4096` for odd `w`:
`RA[u] = Σ_v F_A[v × 8 + u] × e(v)` for `u` = 0..7 when `A` exists (all 0 otherwise), and
`RL[v] = Σ_u F_L[v × 8 + u] × e(u)` when `L` exists. `F_A` and `F_L` include the DC. With `g(0) = 2896` and
`g(w) = 4096` for `w > 0`: after a coefficient of value `val` is decoded at row `v`, column `u`, with
`fq = clamp(val × q[k], −2^20, 2^20)`, `RA[u] −= fq × g(v)` when `A` exists and `RL[v] −= fq × g(u)` when `L` exists.

**The loop.** The state is `zrun = 0`, `prev = 0`, `esum = 0`, `sofar = 0`, `klast = 0`, and a flag `ask = 1`. For
`k` = 1 to 63, with `(v, u)` the row and column of `ZZ[k]`:

1. When `ask` is 1, one bit is decoded by the mixer: 0 means that every coefficient from `k` on is zero, and the block
   ends; 1 clears `ask`. Counters:
   `zm0[cls][klast][bk(sofar, 11)][b8(prev)]`, `zm1[cls][k][b8(cA[k])][b8(cL[k])]`, `zm2[cls][k][bk(esum, 11)]`,
   `zm3[c3][k][b8(cX[k])]`, `zm4[cls][klast][navg]`.
2. The contexts of the coefficient. `a`, `l`, `al`, `ar`, `x` are the absolute values of coefficient `k` of `A`, `L`,
   `AL`, `AR`, `X` (0 for a missing block), and:
   - `s = 3 × (a + l) + al + ar` when `A` and `L` exist, `6 × a + 2 × ar` when only `A` does, `8 × l` otherwise;
     `m1 = bk((s + 1) >> 2, 11)`;
   - `up`, `lf`, `dg`: the absolute values of this block's coefficients at natural positions `ZZ[k] − 8` (when
     `ZZ[k] > 8`), `ZZ[k] − 1` (when `u > 0` and `ZZ[k] > 1`) and `ZZ[k] − 9` (when `u > 0`, `v > 0` and `ZZ[k] > 9`),
     0 otherwise;
   - `lb = bk(cA[k] + cL[k], 11)`; `zr = min(zrun, 3)`; `qk = q[k]`, or 1 when that is 0;
   - `hA` is true when `A` exists and `u > 0`; `hL` when `L` exists and `v > 0`;
   - `pA = clamp(rdiv(RA[u], g(v) × qk), −2047, 2047)` when `hA`, else 0;
     `pL = clamp(rdiv(RL[v], g(u) × qk), −2047, 2047)` when `hL`, else 0;
   - `uA`, when `hA`: with `t` the sum of the absolute values of `A`'s coefficients at rows `v + 1..7` of column `u`,
     0 for `t = 0`, 1 for `t ≤ 2`, 2 for `t ≤ 7`, else 3. `uL`, when `hL`: the same over `L`'s coefficients at
     columns `u + 1..7` of row `v`. Both are 0 otherwise;
   - `pc = (pA + pL) / 2` (C division) when `hA` and `hL`, `pA` when only `hA`, else `pL`;
   - `pat`: bits 0-4 are set when `a`, `l`, `al`, `ar`, `x` are non-zero;
   - `agree`: 0 unless `hA` and `hL`; then 1 when `sgn(pA) = sgn(pL)`, else 2;
   - `tA = sbk(pA)` when `hA`, else 0; `tL = sbk(pL)` when `hL`, else 0.

   The eleven magnitude counters, each with `node` as its last index:
   `z0[cls][k][m1][lb]`, `z1[cls][k][b8(up)][b8(lf)]`, `z2[cls][k][b8(x)][min(m1, 5)]`, `z3[cls][k][b8(a)][b8(l)]`,
   `z4[cls][lb][zr][b8(prev)]`, `z5[cls][k][bk(esum + dg, 11)]`, `z6[c3][k]`, `z7[cls][k][tA][uA]`,
   `z8[cls][k][tL][uL]`, `z9[cls][k][bk(|pc|, 15)][agree]`, `z10[cls][k][pat][zr]`.
3. Unless `k = 63`, one bit with `node = 0`: 0 means the coefficient is zero; then `zrun += 1`, `prev = 0`, and the
   loop goes on with the next `k`. (At `k = 63` the coefficient is not zero: step 1 promised one.)
4. The bit length `e` of the magnitude, from 1: while `e < 15`, one bit with `node = min(e, 11)`; a 1 adds 1 to `e`,
   a 0 ends the count.
5. The magnitude `mag` starts at 1 and takes `e − 1` more bits, high to low; the bit of weight `2^i` is coded under the
   one counter `zma[cls][k][e][i]`.
6. The sign, by the mixer (1 is negative), under `zs0[cls][k][tA][uA]`, `zs1[cls][k][tL][uL]`,
   `zs2[cls][k][sA][sL][sgn(pc)]` (`sA`, `sL`: `sgn` of coefficient `k` of `A` and of `L`, 0 for a missing block) and
   `zsg[cls][k][sgn(pA)][sgn(pL)][bk(|pc|, 5)]`.
7. `z[k]` is set, the edge sums are updated, and `zrun = 0`, `prev = mag`, `esum += mag`, `sofar += 1`, `klast = k`,
   `ask = 1`.

`sofar` at the end is the block's count of non-zero AC coefficients.

### 26.10 DC

The DC is decoded after the block's AC coefficients. `F` is the block's dequantised form with `F[0] = 0`. A pixel line
of a block (scaled by 2^24): for the row `y`, `R_y[x] = Σ_u (Σ_v F[v × 8 + u] × B[v][y]) × B[u][x]`; for
the column `y`, `C_y[x] = Σ_v (Σ_u F[v × 8 + u] × B[u][y]) × B[v][x]`.

For each neighbour that exists, eight differences `d[x] = 3 × a1[x] − a0[x] − 3 × b0[x] + b1[x]`, `x` = 0..7: for `A`,
`a0` and `a1` are rows 6 and 7 of `A` (with its DC) and `b0`, `b1` rows 0 and 1 of this block; for `L`, columns 6 and
7 of `L` and columns 0 and 1 of this block. With `cnt` their number (8 or 16), `total` their sum, `mn` and `mx` the
smallest and largest, `q0 = q[0]` (1 when that is 0) and `unit = 2 × q0 × 8386816`:

- `pred = clamp(rdiv(total, unit × cnt), −32767, 32767)`;
- `unc = bk(min(65535, (mx − mn) × 2 / unit), 18)`;
- `alt = M − pred`, where, with `da` the DC of `A` (of `L` when `A` is missing), `dl` the DC of `L` (of `A` when `L`
  is missing) and `dal` the DC of `AL` (`da` when `AL` is missing): `M = min(da, dl)` when `dal ≥ max(da, dl)`,
  `max(da, dl)` when `dal ≤ min(da, dl)`, else `da + dl − dal`.

With no neighbour: `pred = 0`, `unc = 19`, `alt = 0`. `ub` is 7 when `unc > 18`, else `min(unc / 3, 6)`.

The residual is coded like an AC magnitude, by the mixer with the map, under five counters with `node` as the last
index: `d0[cls][unc]`, `d1[cls][bk(|rA|, 11)][bk(|rL|, 11)]`, `d2[cls][bk(n, 11)][min(ub, 5)]` (`n`: the block's
non-zero AC count), `d3[c3][bk(|rX|, 11)]`, `d4[cls][sbk(alt)]`. One bit with `node = 0`: 0 means the residual is 0.
Otherwise the bit length `e` from 1: while `e < 17`, one bit with `node = e`, a 1 adds 1. The magnitude starts at 1 and
takes `e − 1` more bits, high to low, the bit of weight `2^i` under the one counter `dma[cls][e][i]`. The sign (1 is
negative) is coded under the one counter `dsg[cls][sbk(alt)][j]`, `j = sgn(rL)` when `alt = 0`, else 0.

The DC is `pred + residual`; refuse a value outside −32767..32767. The block's DC residual, for later blocks, is the
residual limited to −32767..32767.

### 26.11 Rebuilding the file

The decoder walks the metadata again as in 26.3. The bytes up to and including each of the first `nscan` scan headers
are copied to the output, and after each the scan's entropy-coded data is written from the coefficients, with the
Huffman tables and the restart interval `Ri` in force at that header (a `DRI` between scans changes it). Each scan
starts with no pending bits, no pending end-of-band run or correction bits, DC predictions of 0 and a restart count
of 0. The metadata after the last of these scan headers follows. Refuse when the result is
not exactly the part's file bytes.

**Bits.** Codes and values are written most significant bit first; after each whole `FF` byte a `00` byte is written.
"Pad" fills the current byte with bits of the value of flags bit 0 (nothing when no bit is pending). Refuse when a
symbol to write has no code in its table.

**MCUs.** A scan of one component codes its `nbw × nbh` blocks row by row (block `m` is at row `m / nbw`, column
`m mod nbw` of the padded grid). A scan of several components codes `mcux × mcuy` MCUs row by row; in each, for each
scan component in scan order, its `v` rows of `h` blocks. With `Ri > 0`, before each MCU whose number is a non-zero
multiple of `Ri`: in a progressive AC scan the pending end-of-band run is written; pad; the marker `FF D0+j` is written
(`j` counts restarts in this scan mod 8); the DC predictions are set to 0. After the last MCU: the pending run in a
progressive AC scan, then pad. When flags bit 1 is set, the last of the `nscan` scans is written for its first `stop`
MCUs only (refuse `stop` above the scan's MCU count), and nothing is written after them: no pending run, no pad, and
the bits of an unfinished byte are dropped.

**A block**, with `Al` the scan's point transform (ITU T.81 Annexes F and G):

- DC, sequential or first progressive pass (`Ss = 0`, `Ah = 0`): `v = z[0] >> Al`; `d = v − prediction`; the prediction
  of that component becomes `v`; the symbol is the bit length `s` of `|d|`, followed by the low `s` bits of `d`
  (of `d − 1` when `d < 0`).
- DC refinement (`Ss = 0`, `Ah > 0`): the one bit `(z[0] >> Al) & 1`.
- AC, sequential: for each non-zero `z[k]`, `k` = 1..63: a symbol `F0` for each 16 of the zeros before it, then the
  symbol `run × 16 + s` (`s` the bit length of `|z[k]|`) and the low `s` bits of `z[k]` (of `z[k] − 1` when negative).
  When the block ends in zeros, the symbol `00`.
- AC, first progressive pass (`Ah = 0`): with `a = |z[k]| >> Al` for `k = Ss..Se`: for each non-zero `a`, the pending
  end-of-band run is written first, then `F0` symbols and `run × 16 + s` as above, with the low `s` bits of `a` (of
  the complement of `a` when `z[k] < 0`). When the band ends in zeros, the end-of-band run grows by one, and is
  written when it reaches 32767.
- AC refinement (`Ah > 0`): with `a = |z[k]| >> Al`, and `last` the largest `k` in the band with `a = 1` (0 when
  none). A list of correction bits starts empty. For `k = Ss..Se`: a zero `a` adds to the run. Otherwise: while the
  run is above 15 and `k ≤ last`, the pending end-of-band run is written, then `F0`, then the list (which is
  emptied), and the run drops by 16. Then, when `a > 1`, the bit `a & 1` joins the list; when `a = 1`, the pending
  end-of-band run is written, then the symbol `run × 16 + 1`, one bit (0 when `z[k] < 0`, else 1), and the list (which
  is emptied), and the run is 0. At the end, when the run is above 0 or the list is not empty: the end-of-band run
  grows by one, the list joins the pending correction bits, and the run is written when it has reached 32767 or more
  than 937 correction bits are pending.
- Writing an end-of-band run `r > 0`: the symbol `n × 16` with `n` the bit length of `r` minus 1, the low `n` bits of
  `r`, then the pending correction bits (which are emptied); the run is 0 again.

This is what the IJG encoder writes.

### 26.12 What the encoder covers

The encoder decodes the scans, writes them again as 26.11 says, and uses kjpg only when that gives the file's own
bytes (it also decodes its own stream before keeping it). Covered: baseline, extended sequential and progressive
Huffman JPEG, 8-bit samples, 1 to 4 components (grey, YCbCr, CMYK and Adobe YCCK), any sampling factors, restart
intervals, several scans, spectral selection and successive approximation, 8- and 16-bit quantisation tables, fill
bytes, trailing bytes, several images in one file. A file that is truncated or damaged inside its scans is coded up to
the last whole MCU before the damage, and the rest is metadata. Not covered, and left to the block's normal coding:
arithmetic-coded, lossless, hierarchical and 12-bit JPEG, a `DNL` segment, a file with no whole MCU of scan data,
and a file whose Huffman-coded data another encoder wrote in a way 26.11 does not reproduce.

### 26.13 Test coverage

`tests/v12/codecs/kjpg/` holds ten frames with a kjpg block (written at -U by the build `frames.json` names, from
files of `tests/jpeg` with a restart interval: baseline and progressive, restart intervals of one MCU and of rows,
optimised tables, CMYK, a truncated file, a wrong restart number, a missing end marker; the encoder has since coded
three of them the general way, the CMYK file, the progressive file with a marker every five blocks and the file with
a wrong restart number, which fail its tests above, and their frames stay as decoder tests) and `tests/vectors/kjpg/` twelve bare kjpg streams for variants the
encoder's gate does not route (grey, 4:2:0, 4:4:4, 4:1:1, mixed factors, two images in two parts, deep successive
approximation, a 1×1 image, 16-bit quantisation tables, a truncated progressive file, fill bytes, trailing bytes).
`tests/kjpg_reference.py` decodes all of them to their originals (in `make check`), and `tests/check_v12_frames.py`
decodes the frames through the command line. `tests/make_kjpg_frames.py` wrote both sets.

`tests/test_kjpg.c` and `tests/test_kjpg.sh` (in `make check`; `make check-kjpg` under ASan/UBSan) code 48 JPEG
variants of one generated picture and one picture of flat tiles (`tests/jpeg`, made by
`benchmark/jpeg/make_variants.sh`) directly and through the command line at -U (and -9, which does not use the codec)
with 1 and 4 threads, and decode cut and damaged streams. Five files with a restart interval that fail the encoder's
tests (the flat tiles, the CMYK file and a progressive file, which a fast LZ pass shortens; a damaged file, whose
stream is above the bar; a file with optimised tables, which is stored) must not come out as kjpg frames, nor larger
than they did before the codec existed. `tests/test_decoder_hardening.c` checks that a graph leaf naming codec 52 is refused, counts
every allocation of the codec against the declared figures (a part whose header declares fewer blocks than its frame
has, `fuzz/regressions/fuzz_kjpg`, must be refused before the frame's memory is taken), and decodes streams at and
past the bounds on the parts of a stream (26.1).
`fuzz/fuzz_kjpg.c` runs the decoder on arbitrary streams and the round trip on arbitrary files.
`benchmark/determinism` pins two kjpg frames.

## 27. Columnar frames (codec 57): Parquet and Arrow IPC files

A frame whose single block has codec 57 holds a whole Parquet file or Arrow IPC file as a **layout**: the file's bytes
sorted into streams (page headers, levels, each column's values), with the Snappy-compressed pages of a Parquet file
replaced by their uncompressed content. The decoder rebuilds the file byte for byte, compressing those pages again
with the compressor of section 27.3 (`src/codecs/kcol.c`, `src/algo/snappy.c`). The decoder needs no knowledge of
Parquet, Thrift or Arrow: the layout says where every byte goes. The encoder decodes every layout it writes and
compares it with the input; a file that does not come back is coded normally. Written at ultra with the rebuild
switch only (`-Ue`). `tests/kcol_reference.py` is the independent decoder of this section; it decodes the frames
`tests/v12/codecs/kcol/` (section 27.5). All integers are unsigned; varints are as in section 14.1 (7 bits per byte,
low first, at most 10 bytes).

### 27.1 Frame

The rules of a video frame (section 7.3) apply:
- `nblocks = 1`, `raw = orig`, flag bit 0 clear and tflag 0;
- the plan is `0,0,0,0`;
- the rest of the payload is a complete nested version-12 frame whose last payload ends exactly at the end of the
  block, and which holds no whole-frame codec (section 7.3);
- the outer block's checksum (section 5.1) covers the original file.

The nested frame decodes to the layout. With `tn` its original size (its header's `orig`), refuse the frame when
`tn = 0` or `tn > 10·raw + 2^20`, before decoding the nested frame. Refuse it when `memd` is 0 or below the figure of
section 27.4. Codec 57 anywhere else is corrupt: as one of several blocks, inside a nested frame, or as a graph leaf
(section 7.4) in any mode.

### 27.2 Layout

```
layout  := "KCL1" | varint ncol | ns x varint length | the ns streams, in order, each of its length
streams := CTRL | HDR | LEV | GAP | FOOT | KEEP | then for each column c < ncol: VAL c | LEN c | BYT c | OTH c
```

`ns = 6 + 4·ncol`. Refuse when the layout is shorter than 5 bytes, the magic differs, `ncol > 4096`, a length exceeds
`tn`, or the lengths do not add up to exactly the bytes after them. Every stream is read from its start, each read
taking the next bytes; a read past a stream's end is refused.

The file is written from its first byte by the ops of CTRL, each a varint and its arguments (varints), until op 2.
`n` is the file's size (`raw`) and `pos` the bytes written so far; an op that would write past `n` is refused.

| op | arguments | writes |
|---|---|---|
| 0 | `len` | `len` bytes of GAP |
| 1 | `hlen`, `form`, ... | `hlen` bytes of HDR (a page header), then the page body by `form` (below) |
| 2 | | ends the ops: the whole FOOT stream follows, and must end the file exactly (`pos + |FOOT| = n`) |
| 3 | `col`, `len` | `len` bytes of VAL `col` (`col < ncol`) |

Any other op is refused. The page body of op 1:

| form | arguments | writes |
|---|---|---|
| 0 | `len` | `len` bytes of KEEP |
| 1 | `col`, `pre`, `lev`, `kind`, `cnt` | `pre` bytes of LEV, then the page content `U` |
| 2 | `var`, `col`, `pre`, `lev`, `kind`, `cnt` | `pre` bytes of LEV, then `snappy(var, U)` (section 27.3) |

Refuse `form > 2`, `var ≥ 8`, `col ≥ ncol` and `kind > 2`. The page content `U` is `lev` bytes of LEV followed by the
values:
- `kind` 0: `cnt` bytes of OTH `col`;
- `kind` 1: `cnt` bytes of VAL `col`;
- `kind` 2: `cnt` values; each is 4 bytes of LEN `col`, written as they are, then as many bytes of BYT `col` as those
  4 bytes say (a little-endian 32-bit number). Refuse when LEN `col` holds fewer than `4·cnt` bytes or BYT `col` fewer
  than the sum of the lengths.

With `ulen` the length of `U`, refuse `ulen > tn`. For form 2, refuse a page whose scratch (section 27.4) exceeds
what the frame declares, before any buffer for it is allocated.

After op 2 and FOOT, every stream must be used up exactly and `pos = n`; otherwise the frame is refused. The block
checksum is then checked over the file.

### 27.3 The Snappy compressor

`snappy(var, U)` must give exactly these bytes; it is the block compressor of google/snappy (`CompressFragment`), whose
output differs between releases and builds, so `var` names one of 8 variants. `ld32(i)` is the little-endian 32-bit
number at byte `i` of the fragment; all products are modulo 2^32.

The output is the length of `U` as a varint (7 bits per byte, low first), then each **fragment** of `U` in turn: 65536
bytes, the last one shorter. A fragment of `f` bytes is coded on its own with a table of `ts = 2^tb` entries, all 0,
where `tb` is the least number with `2^tb ≥ f`, at least 8 and at most `maxb`: 14 when `var & 3 ≥ 2`, else 15.
Positions are relative to the fragment's start. The table index of a 32-bit number `w`:

| `var & 3` | index |
|---|---|
| 0 | `(((w × 0x1e35a7bd) >> 16) & (2·(ts − 1))) >> 1` |
| 1 | `(crc(w xor 2·(ts − 1)) & (2·(ts − 1))) >> 1` |
| 2 | `((w × 0x1e35a7bd) >> 18) & (ts − 1)` |
| 3 | `(w × 0x1e35a7bd) >> (32 − tb)` |

`crc(c)` is four steps of `c = T[c & 255] xor (c >> 8)`, with `T` the CRC-32C table (reflected polynomial 0x82F63B78:
`T[i]` is `i` after 8 steps of `x = (x >> 1) xor 0x82F63B78` when `x` is odd, else `x >> 1`); no inversion before or
after.

```
ip = 0; end = f
if f >= 15:
    limit = end - 15
    loop:
        next_emit = ip; ip = ip + 1; skip = 32
        loop:                                         # find a position whose 4 bytes were seen
            w = ld32(ip); h = index(w)
            if var & 4: step = skip >> 5; skip = skip + 1
            else:       step = skip >> 5; skip = skip + step
            next = ip + step
            if next > limit: ip = next_emit; go to rest
            cand = table[h]; table[h] = ip
            if ld32(cand) = w: leave this loop
            ip = next
        literal(next_emit, ip)
        loop:                                         # copies, while the next position matches too
            b = ip; q = the first position >= ip + 4 with q = end or byte[cand + (q - ip)] != byte[q]
            ip = q; copy(b - cand, q - b)
            if ip >= limit: go to rest
            table[index(ld32(ip - 1))] = ip - 1
            h = index(ld32(ip)); cand = table[h]; table[h] = ip
            if ld32(ip) != ld32(cand): leave this loop
rest:
if ip < end: literal(ip, end)
```

- `literal(a, b)` writes the bytes `[a, b)`. With `m = b − a − 1`: one byte `m << 2` when `m < 60`; otherwise one byte
  `(59 + c) << 2` and `m` in `c` bytes, low first, where `c` is 1 for `m < 2^8`, 2 for `m < 2^16`, 3 for `m < 2^24`,
  else 4. The bytes follow.
- `copy(off, len)` (`len ≥ 4`): when `len ≥ 12`, first `copy1(off, 64)` while `len ≥ 68` (each takes 64 off `len`),
  then `copy1(off, 60)` once if `len > 64` (taking 60 off); then `copy1(off, len)`.
- `copy1(off, len)` (`4 ≤ len ≤ 64`): two bytes `1 | (len − 4) << 2 | (off >> 8) << 5`, `off & 255` when `len < 12`
  and `off < 2048`; otherwise three bytes `2 | (len − 1) << 2`, `off & 255`, `off >> 8`.

The output is at most `32 + ulen + ⌊ulen / 6⌋` bytes. Every variant is a function of `U` alone.

### 27.4 Declared working set

A columnar frame must declare its working set (`memd ≠ 0`, section 11). The declared bytes must be at least

```
nested + 2·raw + tn + scratch
```

where `nested` is the bytes the nested frame declares (0 if it declares none) and `scratch` is the largest, over the
form-2 pages, of `ulen + 1 + 32 + ulen + ⌊ulen / 6⌋` (0 with no such page): the page and its compressed form, the two
buffers a decoder needs beside the layout and the output. A decoder refuses a frame whose declared bytes are below
`nested + 2·raw + tn` before it allocates the layout, and a page whose scratch exceeds what is left. A decoder that
holds these sizes to the declared figure therefore never allocates more than the frame's header says, whatever the
layout claims. The encoder writes the smallest `memd` that covers the sum.

### 27.5 What the encoder does (not needed to decode), and test coverage

The reference encoder takes this route for a whole file of at most 2^32 − 1 bytes that starts and ends with `PAR1`
and whose footer lists at least one Snappy column chunk, or that starts and ends with `ARROW1` and whose first record
batch is not compressed. From a Parquet file it writes each page header to HDR, the levels to LEV, PLAIN values of
fixed width and dictionary pages to VAL, PLAIN BYTE_ARRAY values to LEN and BYT, other encodings to OTH, bytes
outside the column chunks to GAP, the footer to FOOT, and pages it cannot split (other codecs, or a Snappy page that
no variant re-creates) to KEEP. From an Arrow IPC file it writes each uncompressed body buffer to the VAL stream of
its position in the record batch (op 3) and the rest to GAP. It keeps the frame only when it is smaller than the frame
the level writes without the route, so `-Ue` is never larger than `-U`. Under an explicit memory limit it keeps the
frame only when the figure of section 27.4, rounded as `memd` rounds it, is within the limit. None of this binds a
decoder: any layout that passes section 27.2 is valid.

`tests/v12/codecs/kcol/` holds four frames, written before 0.0.3 by the branch build that added the codec
(`frames.json` names it), from the small files of `tests/kcol/` (made by `tests/kcol/make_seeds.py` with pyarrow 20):
- `seed_snappy.parquet`: data page V1, Snappy, with dictionary pages, nullable and nested columns: 51 pages of form
  2, kinds 0, 1 and 2, levels inside the compressed part (`lev`);
- `seed_v2.parquet`: data page V2 without dictionaries: 23 pages of form 2 and 4 of form 1 (pages V2 leaves
  uncompressed), levels before the compressed part (`pre`);
- `seed_mixed.parquet`: Snappy, gzip and uncompressed column chunks in one file: 24 pages of form 2, 15 of form 1
  and 12 of form 0 (the gzip pages, in KEEP);
- `seed_arrow.feather`: an uncompressed Arrow IPC file: 56 buffers (op 3) between gaps (op 0).

`tests/kcol_reference.py` rebuilds each from its layout and checks the declared figure, then damages each layout and
checks refusals of section 27.2. The frames' 98 Snappy pages all use variant 2 (the Snappy bundled with pyarrow 20),
so that is the variant the reference's compressor is checked on byte for byte; for the other seven it is checked only
to write valid Snappy streams.
`tests/test_decoder_hardening.c` checks the declared-figure rules and that a graph leaf naming codec 57 is refused;
`fuzz/fuzz_kcol.c` runs the layout decoder, the encoder's transform and the Snappy coder on arbitrary bytes.
