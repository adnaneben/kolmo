# Fit-only prediction and copy diagnostics

[fit.csv](fit.csv) covers exactly the 24 generated fit families from
[panel.py](../panel.py) at `68d6982a10a0ccd682b3a41ef824f31176910cb3`.
The script verifies its SHA-256 before generating data. No other populations
are generated or scored. Seed and input digest identify each exposed family.
The rates program starts a fresh process per family, including empty. It
uses no previous-family training. This diagnostic consumes the original
bytes, before any codec transformation.

## Estimators

* Histories before the input are zero-padded. For each order k in 0,1,2 and
  byte pair (context h, successor x), charge each occurrence
  log₂(N(h)/N(h,x)). Summing yields nHk in **bits**, including position zero.
  These hindsight counts omit the cost of transmitting a model. Unique
  contexts drive this estimate to zero even on noise.
* Split each byte MSB first with a distinct binary count at each of its
  255 possible proper prefixes. KT0 uses only this prefix. KT1 additionally
  selects by previous byte. Each node predicts one with
  p=(ones+1/2)/(visits+1). The backoff control uses
  (visits·p₁+8p₀)/(visits+8) with the KT1 visit count. No token or symbol
  outside the stream is free.
* The tree selects the prefix node, its child indexed by the upper four
  bits of the preceding byte and the grandchild indexed by all eight.
  Each internal node mixes its KT and selected child predictions with
  stop weight w initially 1/2. Given the bit, Bayes' rule gives posterior
  w'=w·P(bit|stop)/P(bit|mix) using predictions before counting that bit.
  The next weight is (1+1022w')/1024, equivalent to a symmetric 1/1024
  switch after observing the bit. Both levels update on every visit.
  Every conditional distribution sums to one by convexity. This bounded
  switching predictor differs from fixed-model context tree weighting.
  No CTW redundancy theorem or portable floating-point wire is assumed.
* WB applies a bytewise escape separately per previous byte. For N samples
  with d distinct successors (0<d<256), reserve d/(N+d) for previously
  unseen successors and distribute it uniformly over 256−d. Each known
  successor gets count/(N+d). The sum is (N+d)/(N+d)=1. For d=0 use uniform
  bytes. For d=256 use empirical counts. Escape bits include the uniform
  identity cost and are already in the WB price. This is the explicit
  escape variant here, independent of the binary comparisons.
* Online losses are prequential sums of −log₂ of the actual outcome.
  `start` is the first min(n,256) bytes of those same sums, never additional
  overhead. `held` uses counts and mixture weights frozen after floor(n/2)
  bytes and scores only the remaining bytes. Prefixes and preceding bytes
  are still causal. These are within-file forward diagnostics on exposed
  data. Do not compare held totals directly against full-file lengths.
  Binary Brier scores average (p−bit)². ECE sums the absolute sum of
  prediction errors in each of 16 equal-width p bins, divided by the number
  of bits. Empty scores use zero by convention. Large files dominate sums.

## Integer stream and bounded probes

Only KT1 has a new arithmetic stream. Compute q by rounding 4096·p₁ to
nearest integer, ties up, then clipping to 1..4095. Only integer counts
enter the stream. The reported qKT1 losses use q/4096. Split an inclusive
32-bit interval of width W into floor(W·(4096−q)/4096) points for zero
and the remainder for one. After each update emit common leading bits,
deferring middle-half underflow and resolving each deferred bit as the
complement of the next emitted bit. A stable interval crosses the midpoint
and extends outside the middle half, so W>2³⁰ and both ranges remain
nonempty. Encode the low endpoint as 32 terminal bits resolving outstanding
underflow, then zero-pad to a byte. The decoder initializes a 32-bit
lookahead, tracks the same count path from restored symbols, and checks
the exact endpoint and bit consumption. The valid length includes terminal
bits. Count `8·KT1_B−KT1_valid_bits` for padding. A payload prices
`8·KT1_B` bits in total. Quantization, range rounding, state and padding
can be separated by differencing the ideal, qKT1 and valid/full lengths.
No checksum, method ID or length is stored. The caller supplies n, including
n=0. The algorithm is tested within 2²¹−1 bytes. Decode and encode share
interval routines. This is a rate diagnostic, without independent wire
qualification. H4C1 is the unchanged [C primitive](../c/README.md) under
its own stricter success policy, with its entire private header. All
accepts are read back and compared. Blank payload digests indicate declines.
These different primitive contracts do not establish product superiority.

Probe every available 4-byte key, big endian multiplied by 2654435769 mod
2³², taking its upper 18 bits. Keep only the latest position in each slot.
Verify all four bytes and extend up to 256 bytes, allowing overlap. The
length and distance counts classify exactly the same verified occurrences.
`capped` counts 256-byte hits with more input left, already in len256.
Collisions and newer matches can hide distant repeats. Overlapping hits
cannot all contribute to one parse. This measures opportunity under a
specific probe policy, without free copy edges or an optimality claim.

The source [rates.c](rates.c) and [run.py](run.py) are original Codex
diagnostic code for this research. A dense 2²⁴-counter order-two histogram
alone reserves 64 MiB, in addition to other counts, input and output.
Neither these allocations nor the many log evaluations belong to a proposed
shipping model. No performance inference is made.

## Observations

The 24 fit files contain 2,346,739 bytes. Sums below use each row's rounded
bit totals. The online and held columns cover different byte counts.

| Model | Whole input online bits | Latter halves, frozen bits |
|---|---:|---:|
| KT0 | 9,728,541.537 | 4,951,226.272 |
| KT1 | 7,539,957.071 | 4,110,036.636 |
| Backoff | 7,435,239.488 | 4,016,993.494 |
| Switching tree | 7,080,670.253 | 3,949,270.342 |
| WB | 7,480,740.930 | 4,073,873.167 |

* Empirical H0/H1/H2 totals are 9,710,623.739, 6,849,987.833 and
  3,434,857.588 bits. On noise H2 gives only 53,972.618 bits, but the online
  tree needs 525,888.539 bits against 524,280 input bits. Hindsight H2
  severely overstates the coding opportunity.
* The switching tree beats all four other predictors on 18 files online
  and eight with a frozen fit. Compared only with KT1 its win/tie/loss
  counts move from 21/3/0 to 13/3/8. Of the online 459,286.818-bit
  difference, 242,270.751 bits come from crossing. Frozen offset loses
  36,466.921 bits. A bounded tree therefore merits a quantized experiment
  with domain shifts, without a claim of general superiority. Byte-weighted
  means of within-file online Brier and ECE move from 0.09529 and 0.03123
  for KT1 to 0.08933 and 0.01634 for the tree. Startup slices account for
  24,543.200 and 21,517.812 bits respectively. WB spends 2,098,249.845 bits
  on 241,703 first occurrences within context.
* KT1 integer quantization costs 147.099 bits online. Arithmetic coding
  emits 7,540,854 valid bits including 768 terminal bits and adds 74 pad
  bits for 942,616 B. Subtracting qKT1 and terminal bits leaves −18.17 bits
  of interval rounding across the full panel. A rounded probability can
  favor the realized sequence. This observed difference is no bound.
* Offset contributes 50,729 of 66,492 verified probe hits at distances
  over 65,536. H4C1 uses 85,093 B against 136,954 B of KT1 on offset,
  but 50,673 B against 23,455 B on gray. H4C1 declines empty, one,
  deflate and noise. No comparison assigns zero cost to those declines.

## Replay

From the repository root, serialized with other permitted work, run
`python3 -B research/native59/phase4cdef/guard.py nice -n 10 sh research/native59/phase4h/math/check.sh`.
The default is `cc -O3 -std=c11 -Wall -Wextra -Werror` and `-lm`.
Repeat separately with
`CFLAGS='-O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'`.
Both yielded the identical fit CSV, SHA-256
`29fc22c906b34abb975aa587173f3339a0dd96a21cf6e65196fec5a79d81539d`.
Local optimized rates binary
`fd880c889aabf53893e3b0e01b09f6e7fc207e7cd097123bbcf2fa2659b50991`.
Darwin arm64, Apple clang 21.0.0, Python 3.15.2, one worker, development
serializer and guard. Requested nice 10 was denied. In the detached tree
the exact preregistered Python module came from a scratch copy on
PYTHONPATH. In the integrated tree run.py imports it from the parent
directory. Differences in floating-point libraries or generator versions
may change a replay. Investigate discrepancies rather than weakening the
comparison. No controlled measurements.
