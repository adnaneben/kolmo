# Phase 4C–F independent qualification review

14 December 2026. **Keep the replacements in research.** This review covers the combined draft source at `78866c3dffe8de98220fe35a55bf26867d3a7978`, the historical Phase 2, 3, N4 and P4B1 records, and new untimed file comparisons. No evidence here qualifies a new encoder or changes the freeze gates. Repeat integration checks on the precise chosen candidate before deciding readiness.

[Acceptance](../../../../docs/ACCEPTANCE.md) · [Format](../../../../FORMAT.md) · [Memory](../../../../docs/MEMORY-MODEL.md) · [Baseline](../../../../docs/independence/BASELINE.md) · [Compatibility](../../../../COMPATIBILITY.md) · [Release gates](../../../../RELEASING.md)

## Three issues for integration

1. **Retirement requires a reader that understands the outer format.** The existing `tests/independence/scan_fixtures.py` finds 44/485 files at this checkpoint. An independent directory walk found **46/485** with codec 18, including two rebuilds the old walk misses. In `fuzz/corpus/srbframe/t1.9e.kolmo` and `t2.9e.kolmo`, byte 44 is 58, byte 52 starts a nested v12 frame and byte 96 is 18. Pinned main decodes both. Homebrew 0.0.2 returns status 1, reports “corrupt or unsupported input” and writes no stdout on either. An unconditional “use 0.0.2” migration hint from baseline §8.1 would strand those files. Preserve a compatible pre-retirement reader including the rebuild route and direct users to the appropriate version. Likewise, a historical SQLite wrapper with a nested 18 needs a SQLite-capable producer. It cannot be created with stock 0.0.2 as suggested by baseline Q9.
2. **Raw length alone cannot admit a transformed stream.** FORMAT §6.1 permits table flag 4 to expand a block to `raw + floor(raw/8) + 16384`. At 128 MiB this is 151,011,328 B. P4B1 and the restricted N4 pipeline stop at 134,217,728 B. The last raw length guaranteed to fit this transform is 119,290,084 B. The next can require one byte too much. Other expanding transforms also have a 16 KiB margin. These are permitted maxima, not observed file sizes. Before any stage, check the actual bounded transform length, allocate for that length and choose a deterministic alternative when it is too large. Cover the boundary on both sides and at tight caps. Do not make the output depend on the available crew.
3. **A provisional ID does not authorize graph dispatch.** Baseline §8.1 envisages 59 as a block and leaf. FORMAT §8.1 still lists 5 and 18 and has no 59 row. Acceptance §3b requires NULL registry pointers, direct decode and an explicit graph-leaf refusal test for a new codec. Keep graph use disabled until reconciled. The new wire meaning, graph policy, v13 coordination and migration plan must precede production use. Keep the v12 pins and byte identity rules until owner-approved format changes replace them.

### What the walk verified

[Checkpoint](checkpoint.txt) and [reader results](recovery.tsv) list every affected file. The 46 are 37 direct blocks, four graph leaves, three nested video blocks and two nested rebuild blocks. No 5 or 59 was found. Both CLIs agreed on the other 44. The 34 pinned originals matched byte for byte. For the 12 fuzz fixtures the test records reader outputs and digests, without claiming independent original bytes. All 485 structures were walked, including 54 table segments, PLANES → ZRUN substreams, four SQLite and four columnar children. The synthetic tests also exercise PDF, font, concatenation and absent retirement contexts. They check index traversal only. Golden v4 and v5 arrays each have a single codec 3, flag 4 entry, resolving baseline Q7. Versions 1–5 still require the legacy error.

The first inventory attempt stopped on six files with indexed extensions. After adding extension length and count handling, all six were included. The walker skips section bodies and checks no CRC. It is for trusted inventory only. A future rejection suite needs real archives containing 5, table-segment and nested-leaf 18, and all wrapper contexts, including SQLite, font, PDF and columnar. Test the buffer, file, stream, query, CLI and binding paths, with actionable statuses before retired-codec allocation, zero committed output and retained historical recovery fixtures.

## Qualification matrix

| Requirement | Evidence and remaining work | Status |
| --- | --- | --- |
| §8d SQLite and GIF | [Eight dispositions](../../phase4b/EXPERIMENTS.md) cite the [itemized #57 record](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7689628453). All eight excluded. Preserve the 63/876 changed-frame stock read failures and the combined GIF decode and RSS costs. Confirm the record at freeze. | Recorded decisions only |
| §8a source and bindings | 219 tracked core files. Both sync filters keep 192 and each mirror matches all 192 blobs. Each tree still has seven listed libbsc files, three attributed headers and two libsais source/header files, plus the libsais licence. Build lists still compile them. | Removal blocked |
| Codec 58 and BZip2 | `src/algo/kbz2.c:174` still calls the sorter. Analysis and reconstruction both need it. The N4 rotation prototype matched 1,040 sorts and 72 encodes. Require exact periodic ties, original pointer exceptions, every level, full rebuilds under the same cap and both mirrors. | Consumer remains |
| Distribution and provenance | [Archives](archives.tsv) and build lists audited below. Inspect actual build and link inputs, mirrors and all final distributions. Complete origin, attribution and licence review, including inactive Metal shims. Keep notices and licences. | Open |
| §8b–c compatibility | The current CLIs recovered 34/34 pinned affected files. Two additional unreleased fixtures need pinned main. No new format claim, retirement status or compatibility waiver here. Preserve historical tools and stock decoding. | Open |
| §8c lossless, determinism, safety | [P4B1](../../phase4b/RESULTS.md) recorded 154 optimized and 142 sanitized team checks. Its #149 adapter skipped 1,336 checks, including the full pipeline. LeakSanitizer startup failed. Rerun complete integration, altered frames, sanitizer, fuzz and race checks and cross-reader SHA-256 comparisons for the exact new implementation. | Partial |
| §1 hardware | The old queue documents an Apple M5. Rosetta, object-only x86 builds, runner labels and Linux arm64 are separate evidence. Even a hosted producer/consumer pass covers only its identified builds and frames. Require physical M5, AMD and Intel receipts, actual executed ISA, cross-reads at T1/4/10, forced scalar and fallback paths. No GPU measurement here. | Open |
| #150 admission | [Allocation recheck](checkpoint.txt) below. Need rounded declarations, memory limits and physical peaks for real concurrent jobs, nested routes and calls. | Open |
| §§1–7 effects | [File sizes](ANCHORS.md) use the exposed inputs. Guarded N4 in §52 matched P3 lengths, yet real-data encode and decode remained 1.5–3.4× and 2.4–5.1× codec 18 time. §57 has 643 usable, 41 flagged and 30 unavailable baseline cells. Its three-round repeat alone cannot meet the five-round gate. No transfer of these results to the new builds. | Open |
| §8d final assessment | Require a single performance, compatibility, provenance and package assessment on the exact RC SHA with approved changes and no unresolved defects. | Blocked |

For performance, use separate encode/decode, independent latency, wall, CPU, instructions and peak physical memory. Require rotated, shuffled A/A/B rounds with load gates, recorded seeds and provenanced binaries. Cover every applicable tier and the level below, S0–S3, random and compressed data, all stacking partners, file/pipe/API, dev and sealed data. Report worst cells, order inversions and within-noise results. High-tier and Ultra RSS may not exceed 1.10× in either phase once growth exceeds 4 MiB. Enforce the full §3 rates and §3c rebuild conditions, including switch-off byte identity and same-cap decoding. The permitted probe exception applies only to its stated embedded-stream case.

### Prior review findings

- Phase 2 at `1c564ca7` and Phase 3 at `177eb3bc` used distinct isolated tests. Keep the sorter input cap at the tested 128 MiB. The wider `INT32_MAX` claim is untested. Preserve the packed-shift limit, trusted internal sorted offsets and full frame cost. Price an external raw decline separately.
- Phase 3 M1 remains a provenance question. Credit QLFC future-rank ideas, exponent/mantissa coding, history and context precedents alongside the new queue, integer mixer and code. Similarity tests cannot certify authorship. M2 concerns output-only FNV. Later N4 and P4B1 include header, payload and reconstruction in a CRC. Still bound all lengths independently and withhold output until success.
- M3 gained exact 128 MiB relocation evidence at `de576c84` in both plain and sampled N4 cases on one family. The separate N3 #149 rerun exercised 400 mutated streams with three slots skipped. The N4 partial-crew check used two actual workers for 16 requested. None is a substitute for the new pipeline.
- Keep Phase 3 N1–N5 visible if reusing that model. Decide canonical treatment of singleton coder bits and all-zero lane masks, check the queue head invariant, revisit the missed offset-zero extension and test sampled endpoints independently of checksums. The partial TSan review stopped at 23 of 30 cases. The old window2b overlap remains flagged.
- Preserve Phase 3's runs and skew losses (+728 and +2,154 B), its eight repository regressions, and N4 sparse, blind-retry and two-pass losses. P4B1 improved the two synthetic cases but lost all nine repository cases and the source archive. Keep older decisions separate from new controls.

### Memory accounting

The codec 18 encoder's governor estimate is `6n + 8 MiB` before caller buffers. The baseline measured 216.5 MiB at 32 MiB T10 against 200 MiB estimated. Its decoder separately uses `kmem_buffers(raw) + 5 × (raw + TBL_SLACK(raw)) + 4 MiB` before rounding. Neither expression validates a replacement.

Both saved P4B1 traces contain the same 154 distinct jobs. All explicit peaks fit their bounds. Planning lowered 53 encoder bounds and kept 101. There are 80 positive decoder budgets and 74 zero-scratch decodes. Fifteen revised encoder reservations exceed the old codec 18 estimate. None of the observed explicit heap peaks exceeds it. For example, 16,777,217 zero bytes under policy 0 and 16 workers reserve 239,105,425 B versus 102,793,217 B observed. Allocation interleavings vary. The sole 128 MiB whole-frame family is zeros under policy 3. This covers neither a maximum full sort nor production RSS.

The older N4 automatic arenas of 686 MiB encode and 560 MiB decode (+17 KiB sampled) exclude caller buffers. At 128 MiB the two-attempt encoder with its extra frame plus raw input and output already reserves 1,070 MiB + 48 B before other charges. A decoder's header must cover a **fixed minimum schedule** rounded up via `kmem_code`, with the encoder checking the rounded declaration against the cap. Separately admit extra live work. Sum actual buffers, retained caches, alignment, index, workers, stacks, allocator and route overhead for the scheduled jobs. Keep simultaneous blocks distinct from cooperating workers on one block. Test exact, short and oversized output, same-cap file/stream decode, forced pressure and allocation refusal. Any capacity that succeeds must emit identical bytes. The old optional static QLFC fallback fails that expectation.

### Package coverage and reproduction

[Archive scan](archives.tsv) contains 17 local copies grouped into 14 name/SHA-256 pairs. All six distinct 0.0.x crates contain the 12 review paths and a libsais licence. The five wheel samples each have marker hits in compiled members. No Python sdist, matching Homebrew tarball or exact 0.0.3 artifact was available. Source comparisons are against this checkpoint, so differences in historical packages are expected. Wheel source comparison columns are inapplicable. Marker absence cannot prove independence. The notice-removal PR still needs its own package-contents check.

From this directory, outside exclusive windows, run each command separately. On this host the queue was idle and the commands ran serially. macOS denied the requested nice adjustment. No timings were taken.

```sh
nice -n 19 python3 -B test_audit.py
nice -n 19 python3 -B audit.py | cmp - checkpoint.txt
nice -n 19 python3 -B audit.py --rev HEAD
nice -n 19 python3 -B anchors.py
```

For trusted local packages pass their paths to `python3 -B packages.py --rev HEAD`. Include actual source tarballs, sdists, all wheels and crates. The script reads archives without extracting them or running members. At the checkpoint, seven audit tests passed and `tests/check_release_docs.py` passed against the pinned main CLI, version 0.0.2. Neither result is release approval.
