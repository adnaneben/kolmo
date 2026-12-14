# KRANS output-buffer experiment

Research only. This removes one heap allocation in Kolmo's static rANS encoder.
It changes the order in which the eight independent states are visited.
There is no new codec ID, candidate H change, decoder change or production hook.
These are untimed generated development cases. The differential frame checks
are single-worker. A separate check covers simultaneous disjoint calls.

## Method and origin

The reference checkout for the final run was
`424ba1ce381f84f5bc94b0e91ae0bcce9e5a0841`. The code under test and fixtures
are unchanged from `06e1cefe52dcee5bda5b1857580679a489520722`.
`check.sh` pins the Git blobs for `src/algo/krans.c`, `src/algo/klz.c` and
`research/native59/phase4d/frame.c`. It builds the unmodified KRANS source and
a privately renamed copy in scratch. Only the end of the latter encoder is
replaced by [tail.inc](tail.inc), adapted from Kolmo's Apache-2.0 recurrence
and wire description in `src/algo/krans.{c,h}` by Adnane Aqartit and contributors.
The histogram, normalization, singleton, limit estimate and reciprocal setup
are shared verbatim. The tests use the stock decoder throughout.

Stock reserves `16 * (floor(n / 8) + 2)` bytes to grow eight streams backwards.
Lane k sees only indices k modulo 8. Encoding lanes 7 down to 0, each in reverse
symbol order, lets us prepend words at the end of the supplied output buffer.
The lowest permissible address leaves room for the table already written,
32 state bytes and seven maximum-width varints. Each two-byte write checks
that floor before subtracting. The final header cannot overwrite this tail.
One overlapping memmove replaces eight separate copies of the same word bytes.

## Results

[All rows and SHA-256 hashes](evidence.csv) are identical between optimized and
ASan/UBSan runs. SHA-256 of that CSV is
`a5fee646bbeeeff10ae235a25c0295c32b385188df226d6589d437878a506d5f`.
Each successful frame and every trial payload, including losers, matched by
length and memcmp. Stock decoding reconstructed the original bytes for every
successful candidate payload and frame.

| Generated input | Path | Frame bytes, both | Stock peak B | Packed peak B | Inner destination B |
|---|---|---:|---:|---:|---:|
| skew:8192:20 | P4B1 policy 4 | 1,277 | 26,432 | 10,016 | 10,016 |
| skew:3000000:20 | P4B1 policy 4 | 406,370 | 9,375,832 | 3,375,800 | 3,375,800 |
| text:65536:17 | KLZH2 level 7 | 10,313 | 8,656 | 0 | 5,651 |
| binary:131072:14 | KLZH2 level 7 | 60,265 | 29,520 | 0 | 17,393 |

Peak columns have **different scopes**. The Phase 4D probe counts live requested
heap bytes. P4B1 includes frame, transform, parallel and KRANS objects, including
the inner destination. The unchanged `p4_declared` budget remains conservative.
Seven of nine P4B1 rows never called KRANS and showed no saving.
KLZH2 peaks cover **only KRANS internal requests**. The outer `t2` allocation
remains live during each trial. Its largest capacity per frame is shown separately
as `max_inner_cap`. KLZH2 parser, KHUF, other encoder allocations and caller
buffers remain. The KLZH2 zero in `p4_declared` means inapplicable. Neither
scope measures stack, allocator overhead, RSS, physical footprint or test copies.

- 8,173 direct comparisons yielded 2,412 successes and 5,761 matching refusals.
  Cases cover the empty input, all 0/255 strings through length 9, singletons,
  one active lane at a time for lengths 4,088–4,104 and nine generated fixtures.
  Caps include bound minus one, bound and bound plus 17 with guard bytes.
  Limits include zero, unlimited and the returned length plus or minus one
  and exactly that length. The limit is an estimate. Singletons bypass it.
- 1,149 separate allocation fault probes deliberately diverged. Stock returned
  zero when its first malloc failed. Packed made no request and still decoded
  correctly. A resource failure can therefore change a caller's fallback.
- 24 KLZH2 calls used the real encoder at levels 0, 3 and 7 with one redirected
  KRANS call site. Of 41 trials, 29 declined, two won, seven lost on period
  data and three were in a refused random frame. Both encoders returned zero
  for random and alpha at all three levels. The CSV marks missing frames with
  a dash. No successful frame changed size. No timing or speed conclusion.
- [Concurrent checks](concurrent.csv) release 2, 4 and 10 generated calls from
  one barrier. Every call has a disjoint immutable input, bounded output and
  decode buffer. All outputs equal stock and all stock decodes restore exactly.
  The packed encoder requested zero internal heap while the calls were active.
  At 10 calls, caller output capacities total 901,953 B. The stock encoder's
  per-call scratch formula totals 1,589,568 B. These sums exclude input, output,
  decode, thread stack, allocator and runtime costs. Barrier release proves
  thread-safe concurrent correctness in this harness, not physical overlap or
  a global reservation policy.

## Replay

From the repository root, only when the Mac queue is clear, run sequentially.
The guard monitors the queue. The test process requires background QoS on macOS.
The recorded host was Darwin arm64 with Apple clang 21.0.0. Attempts to set
process priority via nice and taskpolicy were denied. The harness successfully
set and verified background QoS itself. Initial strict compilation exposed
two existing partial struct initializers in klz.c. The warning exemption is
limited to that translation unit.

```sh
set -eu
d=research/native59/phase4cdef
k=$d/krans-pack
mkdir -p build/krans-pack
python3 -B "$d/guard.py" sh "$k/check.sh" > build/krans-pack/opt.csv
cmp "$k/evidence.csv" build/krans-pack/opt.csv
CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer' \
    python3 -B "$d/guard.py" sh "$k/check.sh" > build/krans-pack/san.csv
cmp "$k/evidence.csv" build/krans-pack/san.csv
CFLAGS='-O1 -g -fsanitize=thread -fno-omit-frame-pointer' \
    python3 -B "$d/guard.py" sh "$k/check.sh" > build/krans-pack/tsan.csv
cmp "$k/evidence.csv" build/krans-pack/tsan.csv
cmp "$k/concurrent.csv" build/krans-pack/concurrent.csv
```

## Open risks

Use disjoint input and output and a real writable capacity. Bytes beyond the
returned payload can change, including on failure. Overlapping buffers and
oversized counts beyond stock's representable domain remain unqualified.
Simultaneous disjoint calls now have generated correctness and internal-request
evidence, while their complete physical memory, scheduling and admission remain
unqualified.
A strided pass per lane may lose instruction parallelism or increase cache traffic.
Admission declarations and allocation-failure semantics need separate review.
Keep this isolated pending independent validation, architecture and physical
memory evidence, and controlled timing by Claude. No holdout was accessed.

The concurrent addition was also replayed on Linux x86-64 with GCC. Optimised,
ASan/UBSan and TSan runs produced the checked-in evidence. LeakSanitizer itself
could not start in that executor because it runs under ptrace, so the successful
ASan/UBSan replay used `ASAN_OPTIONS=detect_leaks=0`. This does not establish a
leak check. GCC also diagnoses two existing misleading-indentation lines in
`klz.c`; the replay suppresses that warning only for the unmodified KLZH2
translation unit, as it already does for its partial initialisers.
