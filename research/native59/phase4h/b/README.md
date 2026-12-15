# B · Sorting and local rank models

**Reject the extra local trial as a general improvement.** The 12 generated cases in [trial.csv](trial.csv) total 248,644 raw bytes. The measured HB1 writer saved 37 bytes against the forced shared arm in the same segmented format. The 42 one-byte choices already cost more than that. The exact small split study chose an uncut stream every time. Keep this implementation as a falsifiable control. The comparison to full M and R systems belongs to the parent study.

[Development plan](PLAN.md) · [Wire, proof and memory](FORMAT.md) · [Validation](checks.txt) · [Boundary hashes](edges.csv) · [Cyclic stage](rotate.csv) · [DP](split.csv)

## Results and losses

The three measured arms have identical transforms, run boundaries, model updates and capacity. Best chooses the shorter of two fully encoded alternatives per group. Shared forces selector 0. Local forces selector 1. This comparison isolates stored length. **All three pay for both writer intervals.** A refusal costs the full raw size here. None of these figures include an enclosing container or integrity checks.

| Generated input | HB1 best B | Shared B | Local B |
| --- | ---: | ---: | ---: |
| zero | 14 | 14 | 14 |
| tie | 45 | 46 | 45 |
| sparse | 3,283 | 3,285 | 3,285 |
| skew | 1,769 | 1,769 | 2,012 |
| copy | 5,289 | 5,292 | 5,291 |
| drift | 11,206 | 11,206 | 11,385 |
| break | 10,945 | 10,945 | 11,049 |
| runs | 982 | 982 | 1,067 |
| record | 4,553 | 4,578 | 4,780 |
| uniform, declined | 16,384 | 16,384 | 16,384 |
| wide | 24,233 | 24,239 | 24,297 |
| bands | 45,232 | 45,232 | 45,347 |
| **Total** | **123,935** | **123,972** | **124,956** |

Against shared, five cases save bytes, six accept ties and one jointly declines. Only six of 42 accepted groups prefer the local estimate. On record one good group wins 25 bytes despite a 202-byte loss for forcing the local blend. On skew the blend loses 243 bytes in one group. Smaller than shared within a wire that mandates this selector is a weak test. In a hypothetical shared-only wire with identical restarts and an implicit selector, subtracting 42 bytes from shared leaves 123,930, five fewer than HB1 best. That subtraction is a counterfactual, with no new wire credit.

**Attribution.** On the 11 accepted inputs, 232,260 raw bytes give 145,668 runs including 129,746 singletons. Emitted bytes are 44 magic and chunk tags + 33 row indices + 42 selectors + 97,638 ranks + 1,312 bytes for new symbols + 8,314 lengths + 168 final-state bytes = 107,551. Renormalization bytes are assigned to the triggering event, so adjacent events can contribute bits to each other. No extra padding. The 1,336,273 binary decisions incur 858,323.840 bits of pre-update log loss, summed from rounded rows. The first up-to-1,024 decisions per input contribute 7,254.417 bits. Including final states the actual intervals use 8 × (107,551 − 44 − 33 − 42) = 859,456 bits. Quantization, integer subdivision and termination all contribute to the gap with ideal coding. The selector uses completed streams, so this loss conditions on the selected arm. Each forced arm's prequential loss is separately recorded. H0 and H1 columns are total empirical bits, with H1 obtained as bigram entropy cost minus predecessor cost. They are in-sample descriptions.

On uniform the writer still sorts, prices 217,311 decisions and completes three groups before overflowing both streams in group four. The raw fallback is charged. Columns trial0/1 include both trials' emitted bytes in completed groups including their end states, except that an overflow is right-censored. Partial0/1 count renormalization bytes of an interrupted group. Overflow0/1 count completed groups where the arm ran out of room. Exclude all recorded trial bytes from the emitted raw size. bits_coded counts binary decisions, not bytes or information content. The clean archive path and traced best writer must return identical results on every row.

## Exact small-instance challenge

[study.c](study.c) and [study.py](study.py) implement test-only HBX. This uses three-byte magic and one three-byte primary, with each segment carrying a two-byte little-endian positive run count, selector, normalization and four-byte final state. No fallback or forced shrinkage. Read with the explicit-count branch of the independent reference. HB1 rejects HBX.

For m ≤ 256 runs, let C(i,j) be 7 plus the shorter actual normalization byte count from runs [i,j). At every segment start the shared state is uniquely determined by all preceding runs, regardless of earlier cuts. Only the alternative row and arithmetic intervals reset. Replay a prefix once per i and price all continuations by extending both intervals. Their end states always cost four bytes. The recurrence D(0)=0 and D(j)=min over i<j of D(i)+C(i,j) therefore gives the exact cost excluding the fixed six bytes. Work and stored costs are quadratic in m for a bounded alphabet and bounded run length. The test additionally serializes and independently decodes each chosen path. The grid variant allows intermediate cuts only at multiples of eight. The uncut arm is always available, giving regret at most uncut minus D(m).

**Observed regret zero on all eight cases.** Every optimal solution used one segment, despite best single-cut empirical stationary gains of 4.542 to 256 bits. In particular, repeated structure produces a large apparent benefit on case 7, yet the uncut representation already models that structure and wins after restart costs. The n·I screen applies to independent stationary byte histograms, while these streams share trained rank, recency and length state. The test offers no universal pruning guarantee. Dropping the additional boundary fields is a better next control than spending more on this grid. Case 6 initially exceeded the predeclared run limit. Its assertion stopped the test before serialization. Cases 0–5 were kept. Cases 6 and 7 use their first 256 raw bytes to enforce the run budget.

## Correctness and scope

* [check.c](check.c) compares every binary string of lengths 1–10 against direct suffix and cyclic rotation sorting. 4,092 orders, 10,230 sampled inversions and 7,636 forced sample collisions. Of every binary column and in-range single primary, exactly 2,046 canonical pairs restore, and all 16,388 remaining pairs fail. The generic cyclic control orders ties by increasing start. It is distinct from the KBZ2 contract.
* Normal and ASan+UBSan outputs agree. Exact cap, one-short cap, retry, short raw length on the fixture, all 322 strict truncations, an extra byte and transactional failure checks pass. Four of 2,576 flips still produce structurally accepted streams. An outer integrity check is mandatory. An externally wrong raw length is not generally detectable. The six edge points around the sample stride and 4 MiB chunk boundary have independent Python reads and SHA-256 checks, including a trailing one-byte raw chunk.
* Separate [rotate.c](rotate.c) matches Python sorting of the actual doubled suffixes on 2,046 small words. Three additional periodic inputs use an analytic order based on distinct bytes of the primitive period. All 2,049 cases check the default pointer and an out-of-range refusal. Another 173 tied overrides verify unchanged reconstruction via the independent stable permutation. Hashes in [rotate.csv](rotate.csv) aggregate each row's test sequence. The stage hash includes little-endian size/pointer, column and little-endian start vector for every accepted call, including overrides. The adapter is excluded from b.a. These are synthetic post-RLE stage inputs. No complete BZip2 parser, all-level rebuild, codec 58 integration or binding check.
* No worker implementation, cancellation API, TSan qualification, cross-machine result, physical memory result, timing or production eligibility. Small internal unit tests compare transient objects directly. SHA-256 rows cover the recorded wire experiments, boundary fixtures and rotation-stage batches. Decline rows hash raw fallback. The exploratory smoke checks have no separate hash ledger.

## Reproduction and provenance

Local execution used the project guard and serialized background development slot. Priority reduction was denied by the sandbox. Apple Clang 21.0.0 (clang-2100.4.1.1), arm64-apple-darwin27.2.0, Python 3.15.2. Run on an authorized idle development host only, with a fresh existing absolute scratch directory. Keep other workloads excluded. The aggregate replay consists of the inspected individual commands and includes the resumed split rows. It checks the recorded 64-bit ABI. Different platform sizes or last-digit libm differences require inspection. Never use the instrumented builds for timing.

```sh
python3 -B research/native59/phase4cdef/guard.py nice -n 10 sh research/native59/phase4h/b/replay.sh /absolute/fresh/scratch
```

[binaries.sha256](binaries.sha256) identifies the locally measured builds. Keep instrumented binaries separate. The checkpoint 0cc081013ef53c24e484a9683106f176e2723bf9 in the specialist worktree locked the codec and plan. Subsequent C changes in runs.h are gated by H4B_TRIAL. The locked and final default build.sh objects, archives and cc -E -P -std=c11 outputs compared byte-for-byte equal. The additional reader keyword defaults off. Compiler flags and command order appear in [replay.sh](replay.sh). Linker identities and debug paths may vary across builds.

Codex wrote this Apache-2.0 research code from the suffix and stable-order definitions, prefix doubling, move-to-front ranks, binary count smoothing and interval arithmetic. Prior exposure includes the [public baseline](../../../../docs/independence/BASELINE.md), [Phase 4B design](../../phase4b/DESIGN.md), [4C transform discussion](../../phase4c/transform/README.md), later research notes and [FORMAT.md](../../../../FORMAT.md). This task used no libbsc, libsais or KBZ2 implementation source, code tables or copied models. No clean-room or licensing certification. The prior induced and prefix-refinement sorters, runs, periodic expansion, paired LF and copy-prefilter experiments remain controls. Here radix doubling isolates the entropy comparison, the sampled LF invalidates spent edges, and the shared count path makes actual local arm selection and exact small partition prices independent of earlier cuts. No KLZP or long-copy bypass is assumed. The main unresolved opportunity is rank pricing, responsible for most emitted normalization bytes in this screen. Test cheaper conditional rank alphabets against shared-only continuous coding before reconsidering partition choices.
