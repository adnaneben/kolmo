# P4X1 · paired audit of Claude's section 58

**Decision — keep H experimental and G's diffuse bypass rejected.** This stands after the 16 December correction below. No production promotion or Phase 5 selection follows from this screen. Claude [verified the package and queued the run](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7711754375) and [reported the result](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7711897917). This audit uses the original locked run on 14 December 2026, 22:47:16–22:51:01 Riyadh time (UTC+3). It rechecks observations without running any codec. None of the eight exposed inputs is a sealed qualification input.

## What changed after pairing

The original summary divides arm medians. [Acceptance §1](../../../../docs/ACCEPTANCE.md) calls for a median over ratios paired within each round. For each of 48 input, direction and thread groups we computed all five pairs before aggregation. The two procedures differ. In particular, the reported 17.6× events decode headline is close to G's arm median divided by A's. H's **paired** T1 elapsed multiple is 17.91×. The supplied A control is P4X1 policy 4 **built from the reference objects**. [link.sh](../measurement/link.sh) links A against `ref.o` (the Phase 4B frame, no Phase 4E kernels, `b4_inverse`), while G and H link `full.o` (Phase 4E kernels, `c4_inverse`). A therefore differs from H by build as well as by routing policy. A2 is a byte copy of A, so A/A2 measures run noise only and cannot bound that build difference. Neither control is production main or codec 18.

**Correction, 16 December 2026.** Every H/A ratio below carries an unquantified build term. On the two inputs where A and H wrote identical frames (gray and the trailer, `same_A_H=1` in [cases.csv](cases.csv)), decode H/A runs from 0.37 to 1.027, so that term is large. The headline direction is robust: events and tar decode slow down 13–18×, which the model path dominates, and the tier misses below stand. Separating the two terms needs an arm A′ (policy 4 linked against `full.o`) or H′ (the safe plan against `ref.o`), reported as A′/A for the build and H/A′ for the policy. No such run exists yet.

| T1, H compared with A | Events JSONL | Main source tar |
|---|---:|---:|
| Complete frame, A → H | 18,481 → 14,684 B | 771,343 → 701,828 B |
| Reduction | 20.55% | 9.01% |
| Elapsed time, encode / decode | 7.20× / 17.91× | 6.84× / 13.10× |
| CPU time, encode / decode | 7.20× / 17.91× | 6.84× / 13.10× |
| Combined latency | 10.37× | 9.02× |
| Peak RSS, encode / decode | 6.34× / 7.90× | 1.40× / 1.73× |
| Peak RSS increase, encode / decode | 17,317,888 / 18,087,936 B | 13,123,584 / 21,217,280 B |

Both smaller cases breach the §3 physical-memory screen at T1, T4 and T10, even applying the 4 MiB exemption. Both also miss every standard tier's speed limits. At T1 the High tier needs at least 0.67 encode speed, 0.95 decode speed and at most 1.5× latency. Events measures 0.139, 0.056 and 10.37×. The tar measures 0.146, 0.076 and 9.02×. Even the more permissive Ultra speed floors of 0.5 and 0.8 are missed. This rules out the current model as a general default on the observed tradeoffs. P4X1 has no assigned production level.

The process peak is the [driver's](../measurement/driver.c) cumulative resident high-water mark through the measured operation. It includes input staging, caller buffers and startup. The decode process retains raw input for verification. This does not establish a production memory declaration or a concurrent memory bound. No instruction count, power or tail latency was recorded. Combined latency sums the two direction intervals within a round. It is a derived measure, without file I/O or process launch.

## Retained risks and failures

- On the duplicated-noise trailer, G spent only 0.336 ms on T1 encoding by storing raw. H spent 3.345 ms and recovered **1,045,500 B**. On random input both store raw. H still spent 110.730 ms against G's 0.149 ms. G is below the 1 ms reporting floor in both groups. Preserve absolute observations without scoring those speed ratios. Near-parity of H and G in longer cells does not imply a universally free safety check.
- On that trailer H and A produced identical frames. H decode took longer than both A and A2 in all 15 pairs. Median paired increases were 2.70%, 2.57% and 2.75% at T1, T4 and T10. The corresponding paired A2/A offsets were −0.88%, +0.06% and −1.31%. G decode was sub-millisecond. The A/A2/H medians alone exceeded 1 ms. Because the bytes are identical, this difference comes from the build (`full.o` against `ref.o`), not from H's router. It is an observation, not a §3 regression of H. The earlier wording, "potential §3 cost-without-gain regression", is withdrawn.
- Gray is the other identical-frame input, and there the build difference runs the other way. A decoded in 1.812, 1.798 and 1.807 ms and A2 in 1.815, 1.809 and 1.809 ms. H decoded the same bytes in 0.675, 0.678 and 0.677 ms, an H/A of 0.372, 0.377 and 0.375 at T1, T4 and T10: about **2.7× faster decode**. This too is a build observation, not a policy gain. These three groups are absent from the scored set only because the audit's `controls_below_ms` flag counts H itself (see Evidence below).
- All thread counts produced identical bytes within an arm. Among the 27 groups with all four arm medians at least 1 ms, H/G wall ratios span 0.985–1.010. H's T1/T ratios span 0.993–1.016. The data do not establish useful scaling, especially with single-block cases and a serial model. No extrapolation to large concurrent work.
- The other 21 groups remain visible with a sub-millisecond flag. Above the timing floor, the median paired A2/A ratios span 0.993–1.009, yet individual control pairs deviated by 13.55% on T4 gray encode and 11.03% on T1 tar decode. Keep both observations. The code.x86 T1 decode ratio H/A was 0.937. Gray T1 encode was 0.910. Neither can be attributed to the safe router, because each includes the build term. These are isolated measurements with no production controls.
- [Case-level sizes](cases.csv) join seven exact raw SHA-256 matches to the earlier [main −9 T1 complete-file results](../qualification/ANCHORS.md) and codec 18 prices. H loses to main on code.x86, events and gray. Codec 18 declines random (−3), priced as raw. The trailer has no such comparison. No main or codec 18 time or RSS comparison is possible from these rows. Keep the [two-encoder portfolio](../portfolio/README.md) confined to a separate size study under §3b.

## Evidence and reproduction

[Paired directions](paired.csv) report wall and CPU in milliseconds and RSS in bytes. Individual arms use raw medians. Ratios are medians of five per-round ratios, with the numerator named first. The worst control percentage is the maximum absolute deviation of any single A2/A pair from 1. The two timing flags apply respectively to all four arms and the three A/A2/H arms. [Combined conditions](combined.csv) follow §3 notation. These tables show observed ratios, without converting noise to claimed gains or discarding failures. Threshold flags use unrounded values.

The `controls_below_ms` flag is asymmetric. It takes the minimum over A, A2 **and H**, so a candidate that becomes fast enough to cross under 1 ms drops out of the scored set, while a candidate that slows down never can. Of the 48 groups, 27 have all four arms at or above 1 ms, 36 have A, A2 and H at or above 1 ms, and 39 have A and A2 at or above 1 ms. The three groups the flag hides are exactly the gray decode groups above. The committed CSVs keep the flag as computed. A later audit should apply the floor to A and A2 only, or report every group with A at or above 1 ms. The change belongs in `audit.py:157` and is left to the harness owner.

The [audit](audit.py) verifies hashes of the frozen package, four commit sidecars, all 172 source entries, both runner files, eight raw inputs and 24 prepared frames. It cross-checks 960 rows against original per-cell outputs, raw and frame FNV, expected bytes, restore flags, UTC interval, pre/post load below 4, 64 successful untimed checks, no declines and clean post-run status. It reconstructs the shuffled, rotated order from seed 1896373. Every group used three to five distinct orders. Maximum recorded load was 1.74. The SHA-256 of the private rows.tsv is `76c5b292846ce8b0f3802376f59f67bb8cea2ed88a07c3c92cc45bea1d62a870`.

Run from the repository root of a checkout of the package's CORE commit `189f6373`, while the existing Mac queue is idle. The audit hashes the 172 source entries against that root, and later commits change some of them, including `exchange.c` and the Phase 4B inverse on 16 December. Set RUN to Claude's section 58 evidence directory and BUNDLE to the frozen directory containing cells.tsv, inputs.sha256 and package/. A missing artifact or mismatch stops the audit. No private logs or machine identifiers are included.

```sh
set -eu
p=research/native59/phase4cdef
out=$(mktemp -d)
python3 "$p/guard.py" python3 -B "$p/s58/audit.py" "$RUN" "$BUNDLE" "$out"
for f in cases paired combined; do cmp "$out/$f.csv" "$p/s58/$f.csv"; done
```
