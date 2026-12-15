# F. Independent reads, live requests and diagnostic checks

**Scope.** Internal review using generated diagnostic data only. This work
does not qualify a product, recommend a route, change production code or
exercise any timing, package or independent-evaluation resource. Keep
[#150](https://github.com/adnaneben/kolmo/issues/150) and
[#146](https://github.com/adnaneben/kolmo/issues/146) open. No optional
static retry. [Statistical design](STATISTICS.md) is a proposal only.

## Independent inverse

[Scalar Python reader](independent.py) handles unwrapped E4h1 and IC bodies.
The E reader builds an integer prefix dictionary from canonical subintervals,
resets both distances per epoch and expands overlaps by repeating a bounded
slice of the decoded suffix. It checks all three stream lengths, complete
trees, symbol ranges, zero padding, explicit versus recent distances,
epoch bounds and complete exhaustion. The IC reader expands residuals
separately by lane before reversing the step or base prediction. It checks
canonical gap lengths, nonzero exceptions, mask padding, CRC and exact
consumption. Neither reader is a general container decoder. A legal E
body can decode to different data after damage. Verify metadata and
integrity independently before exposing bytes. The caller supplies trusted
n and must cap it. Python memory is outside C service accounting.

Codex F used the [4H E wire description](../../../phase4h/e/README.md) and
an IC field description supplied by the supplementary C reviewer, based on
that reviewer's source reading. Exposure includes the opening declarations
and column-pricing section of IC, E constants, allocation call sites,
4G and older evidence, and stock KRANS and KLZH2 source. I did not translate
either C inverse or use either author's Python inverse. This is a separate
implementation within the development team. It makes no clean-room or
sealed-review claim. All new files retain the repository licence. Generator
and harness are local, using the repository's [4G ticket code](../../../phase4g/memory/grant.h),
ordinary pthread synchronization and the Python standard library.

## Live overlap check

[Code](pool.c), [cohort rows](pool.csv), [optimized](opt.json),
[ASan and UBSan](asan.json), [TSan](tsan.json). Same Mac
development environment, Darwin arm64 Apple clang 21. No CPU brand or
actual SIMD execution is asserted. All three builds produced the same
cohort ledger and primitive hashes. No suppressions or race exclusions were
used. The source digests identify the E1/E2 and IC translation units
at 91709cc6. For all 33 cohorts per build, each participating thread
holds all its direct codec allocations at once at a barrier. The run
counts encode-only, decode-only and half-and-half teams at 2, 4 and 10
simultaneous calls and each direction at one. There is no meaningful
one-call mix. These are concurrent serial primitives; no inference about
single-file scaling follows.

The preregistered 65,549-byte stripe has one impulse every 211 bytes,
seed 43317. C and Python construct it separately. A successful worker
compares its entire output against the corresponding reference bytes,
checks unchanged source and boundary sentinels, and frees all tracked
requests. The reference bodies are decoded by C and the independent
reader. Truncation by one, appended zero and bad magic all fail independently.
The C program also denies each direct encode and decode allocation in
turn, checks no destination changes or tracked leaks, and compares a retry
at the same capacity. E has two encode allocations, IC one and all readers
one. Fault and retry are serial checks. Denied encode allocations return
zero, indistinguishable through this interface from normal refusal. A
caller cannot safely use this as evidence that falling back always preserves
the same bytes. Require explicit failure propagation or fully provisioned
scratch before adoption.

| Primitive | Payload B | T10 encode requests B | T10 read requests B | Five encode + five read B | T10 encode reservation B |
|---|---:|---:|---:|---:|---:|
| E1 | 1,224 | 46,530,970 | 655,490 | 23,593,230 | 69,534,386 |
| E2 | 1,224 | 47,841,690 | 655,490 | 24,248,590 | 70,845,106 |
| IC | 978 | 9,780 | 655,490 | 332,635 | 23,658,906 |

Two E hashes are identical on this single witness. An early offline
verification message counted the three arms as three distinct bodies.
The corrected verifier counts two distinct bodies directly. These are
private payloads under different integrity contracts. The figures carry
no comparative compression verdict.

For one job with n input bytes, E reserves (4,194,332 + index) + n
encode bytes, with index 393,216 for E1 or 524,288 for E2. IC admits n
and requests only the chosen z on this success. Each decoder requests n.
Add 2n + 2 bytes of disjoint caller slots and canaries, 2 MiB stack and
64 KiB allowance per thread, plus 64 KiB per cohort. A combined ticket
declines at one byte short, admits at the sum, supports pre-dispatch
cancellation and same-cap retry, and stays live until all joins. Subtickets
charge buffers and codec allowance separately. This tests the exact model
threshold, not the physical minimum. An encode reservation can accommodate
the corresponding read in this model. The directions are run at their
own exact thresholds. No in-loop cancellation or process-wide controller
is exercised. The meter is thread-local and compiled into the instrumented
objects. Real allocator overhead, runtime TLS, rounding, guard pages,
stacks actually touched, verification copies, sanitizer overhead, and
other live work are outside direct codec requests. No RSS, virtual
mapping, whole-process peak or admission proof follows.

For a flag-4 table, require checked addition for t ≤ n + floor(n/8) +
16,384 as well as an independent check on the actual transformed length.
The greatest n for which this ceiling is guaranteed ≤ L equals
floor((8(L−16,384)+7)/9) for L ≥ 16,384. For a 2 MiB IC limit this is
1,849,572. At 1,849,573 the bound is one byte too large. The same
threshold for a 128 MiB outer limit is 119,290,084. A raw-length
guard alone cannot justify an inner size claim. Enclosing buffers,
staging for output, metadata and indexes, nested bodies, dictionaries,
rejected probes, retained caches and other active jobs require additional
reservations. The historical [codec-18 counterexample](../../../phase4cdef/codec18-cap/README.md)
still holds. Keep the -7 partially emitted two-member stream and historical
[recovery limits](../../../phase4h/REGRESSIONS.md) visible.

## Findings independent of the new codecs

[1,149 earlier KRANS differences](../../../phase4g/k/README.md) are fully
explained at the site level by the [earlier direct test](../../../phase4cdef/krans-pack/test.c).
Of 1,023 binary words there is one empty and 18 constant words. That
leaves 1,004 nonconstant words, plus 8 × 17 lane probes and nine fixtures.
On these 1,149 cases the original encoder's only allocation, 16 ×
(floor(n/8) + 2) bytes, can be failed. The exact writer bypasses that
allocation. In [the outer transcript](../../../phase4g/k/evidence.txt)
four P4B1 and twelve KLZH2 conditions separately reflect removal of an
outer request. These changes affect refusal semantics. An inner KRANS
failure can leave KLZH2's Huffman stream in place; an outer t2 failure
exits that encoder. The ordinal does not identify an equivalent site
after removal. Review the [parallel primary lane](../../f/) for current
KRANS and TLS evidence. No old matrix was re-executed here.

## Offline and guarded replay

From the root, run each command separately while permitted. The verifier
recomputes all per-row reservation and simultaneous-request totals, checks
raw-input identity, compares build records and counts each wire hash once.
The D validator independently joins every supplementary manifest entry,
requiring even pending cases. It checks trial outcomes against trace and
block facts, accepted byte totals, hash agreement, alternative regret and
nine deliberate invalid records. Only a fresh reproduction can re-hash
the actual output payloads. The ledgers contain digests, not the bytes.

```sh
g=research/native59/phase4cdef/guard.py
f=research/native59/phase4i/checks/f
python3 -B "$g" python3 -B "$f/verify.py"
python3 -B "$g" python3 -B "$f/validate.py"
```

To reproduce only this lane after source verification, supply a fresh
absolute scratch path for D and execute the following through the same
serialization mechanism used by all other lanes.

```sh
for mode in opt asan tsan; do
  python3 -B "$g" sh "$f/pool.sh" "$mode" "$D/$mode" || exit 1
  cmp "$D/$mode/pool.csv" "$f/pool.csv" || exit 1
done
```

For later authorized CI, require the offline ledger and invalid-row
tests first and run the three isolated builds separately. Keep a distinct
physical-architecture check. No workflow changes are proposed in this PR.
