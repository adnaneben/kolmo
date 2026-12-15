# Phase 4I C · sparse columns

**Keep as a targeted experiment.** [The preregistered comparison](PLAN.md)
saves 5,651 body bytes over the same encoder with the two modal-value modes
removed. The four patch cases account for 5,555 bytes. A period of 37 and
diffuse noise defeat both arms. The control is a subset, so adding choices
can only improve or match the minimum size. This says little about selection
cost or performance against an incumbent.

## Evidence

[All 13 rows](panel.jsonl) include input hashes, candidate minima on decline,
and body hashes, widths and per-column triples (mode, bytes including tag,
exception count) on acceptance. [The checker](panel.py) independently prices
every width without pruning and checks both inverses. A decline contributes
the raw length for comparison. No outer frame is included.

| Generated input | Raw B | Full B | Without modal byte B | Full minus control B |
|---|---:|---:|---:|---:|
| tiny | 9 | decline | decline | 0 |
| one-record | 38 | decline | decline | 0 |
| patch-1 | 12,289 | 178 | 285 | −107 |
| patch-8 | 12,289 | 939 | 1,786 | −847 |
| patch-64 | 12,289 | 4,663 | 6,978 | −2,315 |
| patch-177 | 12,289 | 10,003 | decline | −2,286 |
| ragged | 11,272 | 4,410 | 4,431 | −21 |
| staircase | 16,393 | 83 | 83 | 0 |
| islands | 16,393 | 4,028 | 4,045 | −17 |
| edge-padding | 16,365 | 10,331 | 10,335 | −4 |
| drift | 14,985 | 6,937 | 6,991 | −54 |
| wide | 15,947 | decline | decline | 0 |
| diffuse | 16,381 | decline | decline | 0 |
| **Total** | **156,939** | **73,947** | **79,598** | **−5,651** |

A single altered byte inside a constant column usually disrupts two adjacent
differences. A modal byte needs only one exception. A persistent step instead
favors the previous-row predictor. All six modes occur in the full panel.
The encoder inspects the whole column to establish its model, so a sample
of unmodified rows cannot certify a constant column. Scanning up to 32
widths is real work. This experiment supplies no evidence for a cheap gate,
speed advantage, full-frame benefit or promotion.

## Related work

These primary sources put the experiment in context. The implementation
and fixed panel preceded this review. No external implementation was used.

- Chambi et al., [Better bitmap performance with Roaring bitmaps, §2,
  p. 2](https://arxiv.org/pdf/1402.6407#page=2), choose a sorted array or a
  bitmap according to occupancy in a fixed universe. Here column lengths
  vary. A bitmap has a fixed cost for each length, while the exact list
  cost depends on both the count and spacing of exceptions.
- Lemire, Boytsov and Kurz, [SIMD Compression and the Intersection of
  Sorted Integers, p. 8](https://arxiv.org/pdf/1401.6399#page=8), account
  for position metadata alongside exceptional high bits in FastPFOR.
  [Section 5, p. 9](https://arxiv.org/pdf/1401.6399#page=9) explains why
  a strictly increasing list permits subtracting one from each difference.
  IC charges one residual byte per exception and codes each intervening
  count of correct predictions. It can scatter corrections directly into
  staged output, avoiding a separate array of exception positions.
- Boutell et al., [PNG 1.0, RFC 2083 §6.4, pp. 33–34](https://www.rfc-editor.org/rfc/rfc2083.html#section-6.4),
  define an invertible modulo-256 difference against the preceding row.
  IC additionally pays for a modal step per predicted column. One previous
  decoded byte suffices for the recurrence.

## IC body

[The C primitive](c.c) assumes disjoint buffers and exact lengths.
`i4c_enc` returns zero on decline, including insufficient capacity and
allocation failure. `i4c_dec` returns zero on success. The caller's output
changes only on success. A valid body has 12 ≤ z < n ≤ 2²¹. It begins with
ASCII IC, three little-endian bytes for n, one byte for width w in
1..min(n,32), and the four little-endian bytes of the IEEE CRC-32 over
the original input. n must agree with the caller's expectation.

Visit columns j from 0 to w−1. Column j comprises the bytes at positions
j + rw for r = 0 through m−1, with m = 1 + floor((n−1−j)/w). Each column
starts with a tag byte, immediately followed by its own data.

| Tag | Model | Remaining bytes |
|---|---|---|
| 0 | Raw | m bytes in row order |
| 1 | Constant | One repeated byte |
| 2, 3 | Modal value | One base byte, then map or gaps over m rows |
| 4, 5 | Modular step | First byte and step, then map or gaps over m−1 remaining rows |

For each covered position, predict the base or the previous decoded byte
plus the step. All byte arithmetic wraps modulo 256. Encode a nonzero
difference from the prediction as an exception. Define s as the covered
length and k as the number of exceptions. Require k < s.

- Maps (tags 2 and 4) occupy ceil(s/8) bytes, least significant bit first,
  with unused bits zero. Follow with k nonzero residuals in set-bit order.
- Gaps (tags 3 and 5) start with k. Each entry gives a skip from the next
  unconsumed position followed by a nonzero residual. The skip must land
  inside the covered span. Encode k and skips as shortest unsigned
  little-endian base-128 integers with continuation bit 7 and at most
  three bytes. All are strictly below 2²¹.

The first decoded value of a step column is explicit. By induction each
prediction then has the same source as in the encoder. Adding the marked
residual, or zero elsewhere, restores the current byte. The columns cover
each position once, including the last incomplete row. C scatters residuals
and then reconstructs. [Python](ref.py) processes positions in order with
one pending exception. Both require complete consumption and the raw CRC.
The checksum detects accidental errors and offers no authentication.
The reader accepts any well-formed representation, including nonoptimal
model choices.

The encoder computes histograms of bytes and adjacent modular differences,
with lowest symbol breaking ties. It prices the above representations for
those two modes and selects by byte count, then tag, then smallest width
among equally priced plans. The ten-byte header is always included.
Partial costs and a lower bound of two bytes per column permit pruning.
The minimum is over this specified menu. A different base could trade
more exceptions for smaller gaps.

## Work and memory

Each width costs at most one histogram pass and two gap-pricing passes
over the input, plus clearing and searching at most two 256-entry
histograms per column. Thus a conservative search bound is 96n row visits
and 528 column evaluations, followed by emission, CRC and copy. Each
decode visits at most n exception positions and n reconstructed bytes
before CRC and copy. These are operation bounds.

The C encoder has two 32-element arrays of `Column` and two 256-element
arrays of 32-bit counters, one counter array in the control. Each arm
allocates only z staging bytes after a plan fits. The C decoder allocates
n zeroed bytes and uses no column-sized helper. Including caller buffers,
the byte totals excluding stack, allocator overhead and library internals
are n + cap + z to encode and z + 2n to decode. With cap = n both totals
stay below 6 MiB.

For these specific unsanitized builds, `cc -std=c11 -O2 -fstack-usage -c
c.c` with and without `-DI4C_NO_MODAL` reported static frames of 3,776 bytes
for the full encoder, 2,736 for the control, 80 for either decoder and
zero for checksum. The other helpers inlined. This accounts for codec
frames only. Compiler flags, libraries, Python, outer framing and concurrent
calls change the overall memory footprint.

## Replay

Run the following in this directory in a serial macOS job with a fresh
absolute scratch directory in `SCR`. The recorded builds used Apple Clang
21.0.0 on arm64 and Python 3.9.6. The flags below enable AddressSanitizer
and UndefinedBehaviorSanitizer for the standalone boundary tests. This
makes no claim about leak checking or other callers.

```sh
set -eu
export PYTHONDONTWRITEBYTECODE=1
for arm in full control
do
    flag=''
    test "$arm" = full || flag='-DI4C_NO_MODAL'
    cc -std=c11 -O2 -Wall -Wextra -Wconversion -Werror -pedantic $flag \
        -dynamiclib c.c -o "$SCR/$arm.dylib"
    cc -std=c11 -O1 -g -Wall -Wextra -Wconversion -Werror -pedantic \
        -fsanitize=address,undefined -fno-sanitize-recover=all \
        -fno-omit-frame-pointer $flag bounds.c -o "$SCR/bounds-$arm"
    printf '%s ' "$arm"
    "$SCR/bounds-$arm"
done
python3 vectors.py "$SCR/full.dylib" "$SCR/control.dylib"
python3 panel.py "$SCR/full.dylib" "$SCR/control.dylib" > "$SCR/panel.jsonl"
cmp panel.jsonl "$SCR/panel.jsonl"
```

Observed output from [bounds.c](bounds.c) and [vectors.py](vectors.py)

```text
full accepts=24 declines=13 truncations=605 flips=4528 same_output=0
control accepts=24 declines=13 truncations=610 flips=4528 same_output=0
handwritten bodies, both C builds and Python: accepted=6 rejected=20
```

Both sanitizer runs completed without diagnostics. For each accepted fixture
the harness checks the exact compressed capacity, one byte short, failed
allocation on each side, wrong raw size in each direction, trailing bytes,
truncation and successful retry. It flips every bit of bodies for fixtures
through 1,024 raw bytes. None of those mutations passed. It checks every
shorter length through z = 80 and the first twelve lengths plus z−1 above
that. Separate checks include empty, minimal and 2 MiB inputs, over-limit
calls and skips across 127/128 and 16,383/16,384. The independent handwritten
vectors include malformed bodies with a correct raw checksum.
