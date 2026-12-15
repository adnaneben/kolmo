# F · Independent blocks and their cost

**Reject a mandatory 8 KiB restart.** Each of the four new primitives
passed the fixed-format round trips below. All four lost almost the entire
benefit of a long repetition at these boundaries. Exposed synthetic S0/S1
development only, no level, routing, shipping container, legacy codec or
product comparison. All byte counts below include the entire private F4JP
frame. There were no timing measurements.

## Counterexamples

Each cell gives whole → 8 KiB bytes (split minus whole). The 8 KiB
representation has the same bytes at T1, T4 and T10. The whole control
uses a single worker. The size differences measure representation changes.
They say nothing about throughput.

| Input | [B](evidence/b-opt.json) | [C](evidence/c-opt.json) | [D](evidence/d-opt.json) | [E](evidence/e-opt.json) |
|---|---:|---:|---:|---:|
| Echo, 98,305 B | 8,747 → 98,377 (+89,630) | 11,318 → 98,377 (+87,059) | 8,903 → 98,377 (+89,474) | 8,298 → 98,377 (+90,079) |
| Ties, 114,687 B | 49 → 377 (+328) | 84 → 897 (+813) | 46 → 331 (+285) | 66 → 459 (+393) |
| Drift, 131,072 B | 56,205 → 56,282 (+77) | 61,847 → 65,581 (+3,734) | 62,425 → 61,432 (−993) | 54,564 → 52,254 (−2,310) |

[Generator](check.py) uses SHAKE256 with public domain strings beginning
`F4JPv1/20261215/`. Echo repeats an 8,209-byte noise tile then adds
a 17-byte unrelated trailer. Each independent 8,192-byte block has no
second observation of any tile position. Each of 13 blocks including
the last single byte falls back to raw in all arms. Ties repeats a
five-byte pattern up to one byte short of 14 blocks. Drift cycles
through a 37-byte record, fresh noise, a quadratic byte ramp and zeros.
It ends exactly on block 16. Four noise blocks go raw for each codec.
Boundaries alone add 48/52/60 B over one block. The remaining deltas
are the actual payload and fallback effects, including model restarts.

A targeted [E follow-up](evidence/e-coarse.json) uses 32 KiB instead.
Echo costs 24,772 B, recovering 73,605 B against fine splitting but
losing 16,474 B against whole. Ties costs 147 B (+81 against whole).
Drift costs 57,508 B (+2,944 against whole, +5,254 against fine).
The three inputs each produce four jobs. T1/4/10 requests use 1/4/4
workers. [coarse.py](coarse.py) generates checked scratch substitutions
from the frozen F driver and test plan, with mode 2 for this new width
and unchanged E. This is an optimized build and reciprocal Python read
only. The whole and fine controls remain from the first experiment.

Cold start on prefixes of the repeating record, in complete bytes,
is a separate diagnostic. C declines 64 B and pays 24 B of outer
overhead. Empty and one-byte inputs cost 20 and 25 B for every arm.
All prefixes have a single block. No model state crosses blocks.

| Input B | B | C | D | E |
|---:|---:|---:|---:|---:|
| 64 | 78 | 88 | 68 | 83 |
| 256 | 81 | 158 | 72 | 84 |
| 1,024 | 83 | 158 | 73 | 84 |
| 4,096 | 84 | 159 | 74 | 84 |
| 8,192 | 93 | 159 | 74 | 84 |

## Wire contract and execution

The 20-byte header stores bytes `F4JP`, lowercase ASCII arm, version 1,
mode, zero, then little-endian uint32 original length, CRC32 of original
and CRC32 over bytes 0–15 followed by bytes 20–end. Mode 0 permits
one block of up to 131,072 B. Mode 1 cuts every 8,192 B and the E
follow-up mode 2 every 32,768 B. The individual test entry points
admit only their caller-selected modes. Zero input implies no blocks.
Each block contributes one uint32 directory entry with raw flag in
bit 31 and stored length below. In order, append payloads without
padding. Raw length must equal the derived plain block length. Coded
length must be positive and strictly shorter. The tests reject excess
bytes. CRC32 detects accidental corruption and gives no authenticity.
No v12 ID or stock reader can consume this format.

[driver.c](driver.c) verifies lengths, identity and outer CRC before
dispatch, keeps sources immutable and stages all results in disjoint
slices. The first job of every started worker has its index. The rest
are claimed via atomic fetch-add. At T1 the same loop runs serially.
Only the coordinator assembles output in index order after all joins.
Decode commits only after checking original CRC. Each trial offers
`2n+4096` bytes per primitive, even for tiny inputs. Failed allocation
overrides a decline. A true decline writes raw. All accepted primitive
payloads, including whole, are independently decoded using the authors'
Python specifications in the optimized pass. F checks the directory,
checksums and exact lengths separately with Python struct and zlib.
The C driver compares each capacity and team replay against its wide
T1 result byte for byte. Python additionally checks SHA-256 of input,
frame and restoration. Other builds reproduce these digests.

## Memory and scheduling

Per direction `fixed` adds actual input and exact caller output capacity,
one staging allocation (minimum 1 B, decode n or encode 2n+4096k for k
blocks), Plan and ten Arg slots, and a provisional 64 KiB coordinator
allowance. `pool` adds each admitted worker's requested 2 MiB pthread stack,
64 KiB allowance and maximum live codec request across the blocks. For
[the measured allocator](trace.h) a live request includes its prefix
(8 B here). Reader raw blocks have no codec requests. There is no outer
transform or shared dictionary. A wide initial pass limits each job to
16 MiB of codec heap, then the test replays with the observed maximum
per worker. This is **input-dependent admission**, unsuitable as a
production bound. The admission test counts possible simultaneous peaks.
No claim is made that those allocations actually overlapped.

| Drift, 8 KiB | Encode requests, cumulative | Decode requests, cumulative | T10 encode pool | T10 decode pool |
|---|---:|---:|---:|---:|
| B | 3,845,504 | 2,096,976 | 24,613,058 | 23,760,490 |
| C | 7,868,544 | 5,606,496 | 27,136,677 | 26,694,309 |
| D | 11,883,440 | 8,912,592 | 29,641,758 | 29,445,160 |
| E | 67,240,384 | 98,304 | 64,230,750 | 22,090,742 |

Drift E encode requests 4,194,332 zeroed bytes whole, 16,777,328 at
32 KiB and 67,109,312 at 8 KiB. D requests 865,595 whole versus
11,883,440 at 8 KiB. These are logical initialization volumes. They
exclude additional model writes. Neither bandwidth nor cache traffic
was measured. E's T10 optimized Drift encoder assigned 8,192–32,768
input bytes per worker, a maximum 2.5× the team mean. The E T10 Ties
decoder assigned 8,192–32,767 B, maximum 2.86× the mean. These are
observed ownership counts. Jobs can differ in cost, start at different
times or run without overlap. A serial fraction, speedup or scaling
claim would require new measurements. The follow-up suggests profiling
reusable E tables with explicit generation tags and charging retained
capacity. It does not establish that the change would pay for itself.

The tests assert zero tracked bytes at every worker job return. A
thread-local meter pointer is cleared on return. There is no retained
codec workspace in this harness. Request interception covers direct
malloc, calloc and free in the four independent archives. It cannot
bound allocator metadata, page rounding, pthread guards, other runtime
TLS, stack high-water, resident memory or sanitizer overhead. Verification
copies and test fixtures are outside admission. The added prefix can
mask a small underrun from ASan. Independent uninstrumented tests are
still needed. [#150](https://github.com/adnaneben/kolmo/issues/150)
remains open. No production table transforms, fallback trials,
streaming paths, physical pressure or global reservations are exercised.

## Rejection and replay

For each output and tested team the harness verifies exact and one-byte
short admission, exact and (where positive) one-byte short caller
capacity, unchanged failed destination, and retry at the original cap.
At T4 it cancels after worker zero's first job, denies its first codec
allocation when one exists, and reduces the private heap allowance by
one byte when nonzero. Cancellation is cooperative between jobs. There
is no in-loop cancellation or exhaustive per-allocation fault sweep.
Each private frame also faces truncation, trailing data, stale checksum,
recomputed-checksum errors in identity, mode, version, reserved byte,
raw length, original CRC and, for nonempty inputs, directory lengths.
The original CRC case runs all jobs then discards the result. Arbitrary
forged inner streams remain outside this wrapper test.

Apple Clang 21 on Darwin arm64 passed optimized, ASan+UBSan (leak
detection disabled), TSan (no suppressions) and a build disabling
Clang loop and SLP vectorization. The last is a compiler sensitivity
check. It cannot exclude all SIMD instructions or prove dispatch.
Only native arm64 was run. No independent hardware, worker latency,
physical peak or sealed corpus result. The C process and workers
asserted background QoS. The guarded launcher reported nice denied,
so compiler priority is unverified.

Run from the merged research checkout, one guarded invocation at a
time. `--arm e` limits check.py to one arm. During development each
arm used `--root` pointing at its detached checkout and `--record`
to a fresh scratch destination. The scripts fail on changed sources or
mismatching rows. A different ABI triggers wire/digest comparison
and local accounting checks without requiring matching struct sizes.
For libc implementations that require an explicit stddef.h for
max_align_t, export `CC="$PWD/research/native59/phase4h/f/cc-portable.sh"`.
That optional wrapper has no physical Linux result. Scalar flags require Clang.

```sh
g=research/native59/phase4cdef/guard.py
d=research/native59/phase4h/f
python3 -B "$g" python3 -B "$d/check.py"
python3 -B "$g" python3 -B "$d/check.py" --mode asan
python3 -B "$g" python3 -B "$d/check.py" --mode tsan
python3 -B "$g" python3 -B "$d/check.py" --mode scalar
python3 -B "$g" python3 -B "$d/coarse.py"
```

[Evidence](evidence) records inputs, complete frame and restored hashes,
source, compiler, flags, static archive, executable digests and observed
per-job ownership. `blocks` lists plain length, stored length and raw
bit. Each `requests` entry lists allocation count, cumulative payload
requested, calloc bytes and peak live bytes including prefixes.
`layout` gives Plan, Arg, prefix, stack and allowance bytes. Single
worker ownership is implicit. Other builds omit identical rows after
comparison, retaining their own assignments and manifests. A schedule
may change on replay. The first scalar B comparison stopped at the
source-digest gate when trial hooks changed runs.h and ref.py.
[Initial B results](evidence/initial) correspond to 0cc08101. A new
locked comparison on the updated inputs reproduced the entire optimized
row set and optimized executable and archive hashes. The final four
modes pass. F code and fixtures are original. Exposure included the
programme, prior published resource reports, current interfaces and
new private implementations. There has been no clean-room review.
