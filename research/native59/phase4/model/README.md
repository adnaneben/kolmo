# Phase 4 filter and model experiments

## Sparse anchors, iteration 1

The §51 trials at 1 and 8 MiB on the Silesia tar slice used the explicit-distance filter and were 42.5% and 57.3% larger than codec 18. The same filter appeared on all tested binary blocks. The text blocks bypassed the filter. A possible cause is expensive distance and gap fields replacing short and predictable data that would yield especially cheap BWT runs.

The new encoder samples content-defined anchors, using three low bits of a mixed four-byte fingerprint. This selects roughly one position in eight for uniformly distributed fingerprints, without requiring the same alignment at both occurrences. A second fingerprint at offset 124 combines with the first for the index. Only an exact 128-byte comparison allows a bidirectional extension, and a copy requires at least 192 bytes. This limits the worst-case command overhead to 12/192 before BWT, versus 12/32. Repeated strings with no anchor can be missed. A repeated word that always hashes to an anchor can cause dense probing. Matches skip interior positions. Inputs through 4096 bytes reuse the Phase 3 matcher. No adaptive search or per-file exceptions are used.

Both extensions on rejected hits are bounded by the minimum length. Extended matches accepted into the stream never overlap one another in output position. Thus the worst case is linear time for a fixed minimum and alphabet. One last-position table grows in powers of two from 256 to 1,048,576 slots of four bytes. It fits the existing P3 hash bound. The output needs n bytes. The original command syntax, unpacker, integrity and memory reservations are unchanged. An accepted copy frees enough space for at most 12 bytes of metadata plus the 4-byte literal boundary once. Filter decline and the 7/8 cap remain in force for automatic routing.

Compile the Phase 3 pipeline translation unit only with `-Dp3_copies=p4_copies`, link the unmodified filters and `copies.c`. See `build.sh`. Do not rename the original filters in the same build.

## Evidence

Set REVIEW to the root of the local review containing the §51 inputs, the quiet-window log and the frozen reference. Outside all timing windows run `./test.sh` and `./screen.py > /path/to/results.tsv` from this folder. The first test harness build lacked the include path for par.h. After correction both optimised and ASan/UBSan tests reported 1,600 exact-arena copy trials, 937 accepted and 663 declined. The test checks repeatability, bounds canaries and expansion for every accepted copy stream.

`iteration1.tsv` compares P3 adaptive, the same pipeline with sparse anchors, and a control with the prefilter disabled but adaptive coder selection unchanged. The screen verifies exact restoration on every native frame, records the full 24-byte envelope in frame size and separately prices min(frame, raw). It invokes only untimed reference preparation, retaining the default codec 18 return. The cases are development inputs. Text and tar prefixes overlap their longer versions. The repository specimens come from c89c88f2. No sealed holdout, independent timing, new external comparison or production qualification is implied.

| Input | P3 | Sparse | No filter | Codec 18 |
|---|---:|---:|---:|---:|
| Tar 1 MiB | 77,875 | 55,509 | 55,509 | 54,644 |
| Tar 8 MiB | 516,773 | 332,675 | 335,370 | 328,450 |
| Source tar | 645,809 | 631,501 | 631,501 | 618,990 |
| Nine-case total after raw fallback | 4,994,265 | 4,751,655 | 4,755,311 | 4,273,136 |

Five cases improved and four tied P3. Most savings also occur when filtering is disabled. Sparse beats that control by just 3,656 bytes across the screen. It still loses to codec 18 in all nine cases. The 8 MiB tar sort grew from 1,806,994 to 7,013,987 bytes, so a speed regression is plausible and needs a paired window. The grayscale input remained a raw fallback, indicating a diffuse-sample selection failure.

## Provenance

The sparse matcher was implemented locally from first principles using the existing Kolmo P3 explicit-distance wire grammar. No vendor source, constants or probability tables were imported. The baseline remains a QLFC-family future-rank transform with libbsc-style exponent/mantissa binarisation, per-symbol history and an independently implemented integer context mixer as identified in Claude's Phase 3 review. This work makes no clean-room claim. Frozen P3 files remain untouched.

## Interleaved rANS and modular prediction, iteration 2

The P3 diffuse test uses only a marginal histogram. A correlated signal with a broad marginal can therefore fall back to raw storage. The independent rANS experiment samples at most 4096 positions, selects a power-of-two lag up to min(8192,n/4) if pair collisions in its unsigned modular differences increase sufficiently, and entropy-codes the complete residual sequence. Lag zero means identity. Prediction includes every byte before the lag unchanged. The same transition runs backwards over the source for coding and forwards for decoding, requiring no separate residual buffer in the integrated path. The estimator can alias periodic structure and need not minimise entropy. Earlier positions are known at decode.

This is a new implementation of the standard rANS recurrence derived from quotient/remainder partitioning. No third-party source or coding tables were used. Reserve one slot for each present symbol and apportion 4096 minus the live count in cumulative proportion to the residual histogram. For symbol s with start b and frequency f, map r to floor(r/f)·4096 + b + r mod f. The inverse uses s from a 4096-byte slot table and computes floor(r/4096)·f + (r mod 4096) − b. Flush low bytes until r < f·2^19. Before this map r ≥ f·2^11 since a division by 256 from any value ≥ f·2^19 leaves at least that much. Thus the mapped state stays in [2^23,2^31). At most two flushes are needed. Decoding must consume every byte and restore every lane to 2^23. The enclosing research frame handles integrity.

One or four interleaved states use the same stream. A mode byte and alphabet-size byte precede the sorted alphabet. Each frequency except the last takes two little-endian bytes. The last one is implied. The states each cost four little-endian bytes. Header cost is 3·live + 4·states. Runtime is linear with a bounded lag search. The encoder's table arrays total 2 KiB and the decoder's 5 KiB on the stack, plus small scalars, outside the P3 scratch formula.

Run `./ans.sh` for the optimised and ASan/UBSan round-trip, capacity, truncation and final-state tests. Both passed 2,646 trials, digest 667f1c68. Run `./screen.py ablate` with REVIEW configured to reproduce `iteration2.tsv`. The first five size columns are standalone payloads on the original input with no outer wrapper. P3 rANS and KRange include one byte to specify the same lag. The direct four-state and predicted one/four-state columns include all tables, mode and state bytes. No speed inference follows from interleaving. The M4 columns are a separate full-pipeline trial with the sparse matcher plus the new four-state coder only where the P3 pipeline called static rANS. The build emits a distinct private M4 magic. It is an incompatible research experiment.

The grayscale block fell from 786,448 priced bytes to 370,670, still above codec 18 at 360,326. The four-state residual payload (370,646) was 10 bytes larger than the one-state version and lost to the original KRange with the same prediction (370,285). The mixed input picked lag 4, worsening the direct four-state payload by 32,068 bytes. In the full frame this prediction never ran because the pipeline selected BWT. The resulting full envelopes improved six cases and tied three versus P3, with all nine still above codec 18.

## Drift-compensated predictor, iteration 3

Iteration 2's uniform sampling can lock onto a single phase of a periodic signal. The current estimator takes one deterministic pseudo-random sample in each of at most 4096 equal strata. A piecewise-linear integer approximation to the negative entropy term ∑ c log₂ c replaces the collision score. A change requires an estimated improvement over the current choice of more than 1/64 bit per sample. Each lag with a sufficiently common residual (at least 1/32 of the sample) admits a second candidate. Both use the exact same sample positions.

For the second candidate, take the mode of the differences as the drift. At position i, anchor prediction at the previous lagged byte. Adjust the three preceding lagged bytes by one, two and three times the drift respectively to bring them to the anchor's phase. If all three differ from the anchor by at most 16 modulo 256, add the sum of signed deviations divided by four (truncating toward zero) to the anchor. Otherwise keep the single-byte predictor. This limited average reduces the predictor's noise on stable ramps while suppressing smoothing across steep transitions. Prediction is causal. Encoding still sees every predecessor while traversing in reverse. The low nibble encodes lag, bit 4 selects four states, bit 5 requests averaging and adds one drift byte before the alphabet count. The worst-case header is 785 bytes. The descriptor in the TSV omits the interleave bit and has the drift in bits 8 to 15. The KRange and legacy rANS comparison also pay this extra byte.

On the same nine **development** blocks the full M4 trial now totals 4,286,501 B, down 707,764 B vs P3 and still 13,365 B (+0.31%) larger than codec 18. Six wins and three ties against P3. One win and eight losses against codec 18. The grayscale result is 321,294 B vs 360,326 B, using lag 64 with drift 48. This one development case drives the aggregate change from iteration 2. With the same predictor KRange has a smaller standalone payload of 319,196 B vs 321,270 B in four-state rANS. A direct coder swap does not address any loss where BWT and the mixed model were chosen. Filtered long-copy decisions and pre-existing P3 lanes can also interact with the new residual prediction. Further validation must retain declines and per-case regressions.

Current `./screen.py ablate` reproduces `iteration3.tsv`. Iteration 2 remains reproducible at git commit `9c3edb8c`. Current optimised and ASan/UBSan trials cover both smoothed and ordinary predictions with both state counts, 4,970 trials, digest ec184725. No tuning on sealed holdouts. No timing evidence yet.
