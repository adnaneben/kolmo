# IC against unchanged J on additional development probes

**E · reject general replacement on this panel.** The IC modal options
save 148 bytes over removing them, but the full IC service costs 11,512
bytes more than J. Ten wins do not compensate for five losses. The
positive telemetry results remain evidence for a narrower hypothesis.
No timing, production-routing, sealed or independent qualification result.

[Plan](PLAN.md) · [math and literature](MATH.md) · [raw data](rows.jsonl)
· [summary](summary.json) · [compiler, source and binary identities](build.json).
The generator and stops were fixed at `8e9a07a0`; the encoder matches
[91709cc6](https://github.com/adnaneben/kolmo/blob/91709cc6/research/native59/phase4i/c/c.c).
All 15 new inputs have distinct digests outside the original 13. Eight
groups, all synthetic. Closely related variants are diagnostics, not
independent observations.

## Complete private service in bytes

| Case | Raw | IC | Without modal | J | IC − J |
|---|---:|---:|---:|---:|---:|
| Late 127 | 128 | 15 | 16 | 20 | −5 |
| Late 128 | 129 | 16 | 16 | 21 | −5 |
| Late 16,383 | 16,384 | 16 | 17 | 24 | −8 |
| Late 16,384 | 16,385 | 17 | 17 | 25 | −8 |
| Late 65,536 | 65,537 | 17 | 18 | 28 | −11 |
| Nonmodal | 1,037 | 56 | 56 | 46 | +10 |
| Count 127 | 3,937 | 74 | 74 | 353 | −279 |
| Count 128 | 3,968 | 74 | 74 | 355 | −281 |
| Ordered | 8,333 | 1,974 | 1,974 | 4,740 | −2,766 |
| Shuffled | 8,333 | 3,707 | 3,720 | 4,741 | −1,034 |
| Stride switch | 8,145 | 4,814 | 4,814 | 4,817 | −3 |
| Front padding | 13,328 | 9,681 | 9,747 | 4,494 | +5,187 |
| Back padding | 13,328 | 9,683 | 9,749 | 4,494 | +5,189 |
| Slope drift | 7,688 | 5,445 | 5,445 | 33 | +5,412 |
| Packed pages | 2,472 | 2,482 | 2,482 | 2,368 | +114 |
| **All** | **169,132** | **38,071** | **38,219** | **26,559** | **+11,512** |

Each private observation pays the same ten-byte header service. The IC
body already carries it. J receives an IJ header using its existing
stride and nine extra bytes. IR carries zero stride and the whole raw
input on decline. The header covers signature, LE24 raw length, stride
and LE32 CRC32 of raw bytes. Lower-level body lengths and SHA-256 appear
separately. These checks assume exact external packet length. No CZN1
or public ID. IC and the step control each declined packed pages.
Among 14 common accepts IC totals 35,589 bytes, the step control 35,737
and J 24,191. The mean of the eight group ratios of sums is 0.994404
against step and 21.48925214 against J. The single drift group alone
has a ratio of 165. This sensitivity rules out generalization. No
application workload shares were inferred from these controls.

## What the prices explain

- For drift, 3,216 of 7,687 differences match the most frequent step.
  At width one the step map pays 10 + 3 + 961 + 4,471 = 5,445 bytes.
  Other strides cannot beat this, even allowing every legal modal symbol
  and step. A single global step has to transmit almost every byte in
  the other runs. J can represent second differences, mostly zero here.
  The result does not identify which J mode won from bytes alone.
- On the ordered 13-byte telemetry rows the step control captures all
  of the IC advantage over J. After shuffling, modal values save only
  another 13 bytes. A claim attributing the whole advantage to sparse
  exception coding would be incorrect.
- Front and back padding save 66 bytes each against the ablation. IC
  still pays for noisy three-bit fields as full residuals and positions.
  Exact exception selection cannot compensate for that.
- The late probes exercise the skip-length transitions. The nominal
  count cases demonstrate a **bypass**. At stride one the modal-gap
  prices are 267 and 270 bytes including the header, yet both actual
  winners use stride 31 with thirty constant lanes and a perfect
  unit step. Neither selected output tests a 128-count varint.
- All six IC modes appear. Full IC beats the ablation on six probes,
  ties on nine and loses none. [The run-pricing proof](MATH.md)
  explains why expanding base search cannot repair the J losses.

A next experiment could add a single second-difference predictor to
the step alphabet, charging the second seed, predictor ID and dependence
chain. Preregister new irregular drift, off-grid padding, noisy streams
and counters before testing. Reject if it merely fixes this exposed case,
trades away existing wins, or cannot justify its additional work. This
hypothesis was not executed.

## Verification

One guarded untimed ARM64 build, T1, disjoint input/output, capacity n
per arm. All 43 positive outputs restored by the native writer's reader
and by a separate scalar reader ([F](../f/independent.py) for both IC
arms, [4H J reference](../../../phase4h/j/ref.py) for J). Two raw
fallbacks also restored. Full SHA-256 and exact byte checks, body
boundaries and poisoned destination tails included. All 30 IC decisions
agreed with the [all-symbol oracle](oracle.py) on price or refusal and
every emitted mode, seed and step. An additional 8,190 binary strings
checked the run formula. This experiment makes no hardware speed,
memory-peak, cap-concurrency or compatibility claim.

From the repository root, the offline check validates the recorded
observations and reconstructs the summary without running the encoders.

```sh
python3 -B research/native59/phase4cdef/guard.py python3 -B research/native59/phase4i/checks/c/verify.py
```

Only for a separately justified reproduction, [probe.py](probe.py)
takes an empty scratch output directory. Its default sources are the
integrated tree. The initial run read the pinned IC source and the 13
identity checks from a separate checkout. Compare generated rows to the
record, keeping compiler and link identities per build. An eventual CI
check could use the offline validator and retain drift, shuffled rows,
late exceptions, padding and paid fallback as exact regression controls.
