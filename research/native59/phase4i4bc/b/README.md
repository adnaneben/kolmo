# Modular translation coding (TC) · C for shifted patterns, E for general use

**A conditional advantage, heavily concentrated.** On the two preregistered
chord recuts, TC1 costs 233 and 491 B. The 18, HB1 and M KLZMA controls
all cost at least 1,536 and 14,111 B respectively after charging raw on
decline. The long chord has 83 copies covering 15,976 B, all with nonzero
translation. Both cases are evidence about one synthetic pattern. No
automatic route, private container integration, historical compatibility,
end-to-end performance or independent result follows.

[Plan](PLAN.md) at 2a6c2b23 · [Generators](data.py) · [Bitstream](WIRE.md)
· [Native implementation](tc.c) · [Control identities](build.json) ·
[Receipts](rows.jsonl) · [Charged sizes by case](charges.csv) ·
[Contrasts and common accepts](comparisons.jsonl) · [Exact oracle](oracle.py)

## Full panel, T1, external length

24 body inputs totalling 215,040 B. Counts are TC1 wins / ties / losses
against each control. Common accepts use actual sizes when both encoders
returned a positive length. The whole-panel measure charges min(body,raw)
or raw when refused. The same caller and framing are assumed external.
A real archive must also pay its choice, integrity and metadata. The last
two TC1 noise bodies grow and are charged as raw in the diagnostic.

| Control | Charged B | W / T / L | Common | TC1 / control coded B there | Worst TC1 loss B |
|---|---:|---|---:|---:|---:|
| TC1 | 46,967 | 0 / 24 / 0 | 24 | 47,562 / 47,562 | 0 |
| TC0 literals | 48,493 | 18 / 2 / 4 | 24 | 47,562 / 49,085 | math +905 |
| 18 each M, R and R0 | 109,674 | 18 / 2 / 4 | 14 | 23,828 / 34,944 | math +955 |
| M KLZMA 8 | 87,464 | 11 / 2 / 11 | 19 | 27,343 / 50,090 | conflict +1,613 |
| HB1 | 91,497 | 13 / 2 / 9 | 18 | 26,932 / 52,585 | math +1,019 |
| E0 | 84,865 | 14 / 2 / 8 | 21 | 28,643 / 65,409 | dwell +356 |
| E1 | 85,755 | 14 / 2 / 8 | 21 | 28,643 / 66,299 | dwell +356 |
| J | 117,848 | 15 / 3 / 6 | 19 | 26,593 / 80,472 | conflict +2,774 |

**Post hoc challenge.** Exclude chord, light and ramps at both sizes,
the three largest 16 KiB gains vs M KLZMA. On the remaining 18 inputs
TC1 costs 43,237 B versus 39,892 for KLZMA and 42,278 for HB1. The
verdict against both flips. These deletions are sensitivity analysis
only. Even the full panel gives eleven wins and eleven losses against
KLZMA. The 16 KiB conflict recipe deliberately repeats the same difference
key before unrelated successors. TC1's 3,847 copy events cover just
4,032 B. J costs 8,219 B and TC1 10,993 B. Repeated keys alone cannot
justify this route.

The 16 KiB math text yields 12,672 copied bytes without a single nonzero
translation. It uses 3,367 copy events. TC0 costs 2,286 B, TC1 costs
3,191 B and M 18 costs 2,236 B. A high copied fraction is insufficient
even when all copies are exact. The same mechanism is harmful on duet.
In contrast, the 16 KiB light pattern shifts a noisy template by three
between rows and perturbs occasional values. TC1 costs 1,067 B, TC0
1,285 and 18, HB1 and KLZMA all decline. Much of the gain survives in
TC0, which retains the translation predictor. This experiment isolates
the value of *run tokens*. It does not isolate the value of the translated
key against an otherwise identical ordinary-key predictor.

All examples are generated probes. The two lengths are related cuts or
scale variants. In particular conflict and trigger index a second noise
stream backwards from n so are related variants rather than exact prefix
recuts. Several families depend on the same deterministic source, including
the three related template tests. All observations stay exposed.

## Derivation and bounds

Work in the additive group of bytes. Write d[t]=x[t]−x[t−1]. Equality of
the two lagged differences implies the two context triples differ by the
same s at all three positions. Induction extends this identity until the
next unequal difference. Thus a pair of first differences identifies a
candidate source, and x[i−1]−x[j−1] supplies its translation without an
extra transmitted parameter. At distance one this is a constant-slope
continuation. More generally j+r<i+r always, so induction on r also
proves decoding with overlap. The location table stores the newest
position for *each* of the 65,536 keys and observes even the positions
skipped during runs. There is exactly one candidate at each token.

Model a prefix bit with a global Laplace prior P=(g0+1)/(g0+g1+2), then
local probability (l0+4P)/(l0+l1+4). That is a four-pseudocount
shrinkage to the global node. Weight four is an engineering hypothesis,
unfitted. Both nodes count only emitted literals. The flag and gamma trees
use their own counts. A length L costs one flag and 2 floor(log2 L)+1
length decisions in TC1, each probability-coded. In the exact
arithmetic grammar the common tag and four terminal bytes cancel, so TC1
wins over TC0 exactly when it emits fewer normalization bytes. For an
idealized local gain, negative log flags plus lengths must cost less than
the displaced literals after allowing for the subsequent change in model
state. No conversion from decision counts to bytes or wall time. In
[receipts](rows.jsonl), the field bits counts binary decisions.

In a stream of n bytes TC performs at most 9n arithmetic decisions (a
literal takes ≤9 and a run of length L takes ≤2L+1). Each decision
normalizes at most four bytes. Thus 5+36n bounds capacity conservatively.
The harness uses 2n+4096 with explicit failure handling. Counts halve
when their sum reaches 1024. A model or prior total is under 2¹¹, so
the product with the 32-bit interval width fits in 64 bits. Clamping leaves
both subintervals nonempty. A one-point interval necessarily normalizes,
restoring a full width before another decision. Terminal check uses the
lower endpoint and exact consumption. The dictionary and probability
arrays need one zeroed 789,664 B allocation per call, in either direction,
plus caller storage, stack and allocator overhead. Work is linear in n
plus fixed initialization, including one failed extension per run at
most. The single interval, sequential table and overlapping copies require
serial reconstruction. No speed, physical memory or parallelism claim.

## Exact tiny comparison and safety

[Enumerate](tiny.jsonl) all feasible literal/copy paths over 16 fixed
words. TC1's possible source at a position is parse-independent, but
its probabilities, previous-copy state and coder endpoints depend on
the path. Branch over a literal and every positive matching length without
merging states, using an integer half-open writer for each completed path.
Meet the actual tag and terminal payment. Zero in a reported path denotes
a literal, positive values denote lengths. There are 778 complete paths.
The 16 [native](tiny-native.jsonl) greedy words cost 161 B versus 157 B
at the exact per-word minima. Ramp3, cut0, offset1 and offset3 lose one
byte each. A six-byte greedy copy at the end of ramp3 can lose to six
one-byte hits. The solution is exponential and diagnostic only.

TC1 and TC0 reproduced every panel payload under separate scalar and
optimized builds. The Python writer matched all 48 wires exactly and
the 16 greedy tiny wires. Strict truncation by one byte, trailing byte
and illegal tag were refused in the test cells. [F](../f/) independently
checked the vectors and tested longer zero-carry and overlap boundaries.
A wrong externally supplied n can be accepted despite endpoint
validation. An n=1 literal can be flipped to another valid stream. Failed
output can contain a prefix. Bound and authenticate sizes and contents,
stage the destination, and commit it only after exact checks. No direct
public reader or registry path is proposed.

## Origin and reproduction

Original TC code, generators, Python oracle and comparison harness for
this research, under the repository licence. I read the prior mechanism
and outcome reports, private adapters, and part of the independent J
control. This is internal development, with no clean-room attestation.
No third-party source, tables, weights or dictionaries were imported.
The conceptual relatives are Bloom's [LZP](https://doi.org/10.1109/DCC.1996.488353)
(conference record only), Puglisi and Zhukova's
[differential RLZ study](https://doi.org/10.1007/978-3-030-59212-7_7)
on suffix arrays, Cleary and Teahan's
[PPM*](https://citeseerx.ist.psu.edu/document?doi=d0b9829df42cf5ff59340bf096f7a6db90951f20&repid=rep1&type=pdf)
for the context blend motivation, and the
[arithmetic coding paper](https://hdl.handle.net/10289/78) by Moffat,
Neal and Witten for separation of model and coder. No published gain,
model or claim of priority transfers to TC.

Run the enclosing guarded offline verifier. This lane's check is
`python3 -B verify.py` in this directory. It recomputes generator
hashes, tiny optimal and greedy costs, the entire comparison table,
source identities and contrasts. It never calls a native library. On the
original authorized diagnostic run, [experiment.py](experiment.py)
used commands `build D OLD`, `tc D` and `control D OLD` in order,
where D was empty scratch and OLD the verified 4I development libraries
in [builds.json](../../phase4i/evidence/builds.json). The native control
interface was [service.c](../../phase4i/service.c). The recording step
`verify.py record D` ran the Python writer, compared the wires and wrote
new ledgers exclusively. The record cannot reconstruct an ephemeral
native binary from its hash alone. Do not rerun a successful matrix.
