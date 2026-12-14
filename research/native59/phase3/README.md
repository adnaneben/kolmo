# Kolmo 0.0.3 native Phase 3 handoff

Overnight 13–14 December 2026, Riyadh. Isolated branch `codex/native-independence-integration` based on Phase 2 `1c564ca7` and historical main `c89c88f2`. Code and frozen timing driver at `3e56814c8681199d614523a870a0e0cb554021a9`. No production changes. Read [design and bounds](DESIGN.md), [sort proof](sort/README.md), [model](model/README.md), [parallel inverse](chains/README.md), [transform audit](audit/README.md), [packet audit](review/README.md) and [queue instructions](queue/README.md).

**Decision.** Keep the candidate in research. The automatic policy closed all seven development losses. There are two new losses at scale. The new code still needs paired speed, RSS, architecture, worker and holdout qualification. Preserve both mandatory freeze gates and all existing acceptance criteria.

## Action record

1. Confirmed the exact clone, predecessor and base. Read #57, its two Phase 2 handoffs and PR #149. [Claimed the isolated scope](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7676657448). Preserved the scalar and Phase 2 histories and all frozen timing binaries.
2. Parallel work added fused sort 89f3f5aa, sample-chain inversion 879534c3, context models a9048bfb and 9838afc5, rotation audit b9bfecde and packet and scratch audit 2309e516. The independent reviews found no Phase 2 correctness blocker. [Claude also reviewed Phase 2](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7677319131). Partial earlier exposure is disclosed. No clean-room claim.
3. Integrated long-copy and record transforms, independent chunk resets and sampled recovery in 54bc6fa1. Recorded auxiliary rows directly during reverse induction. Tightened automatic memory use and corrected the general decoder query after review caught short sampled frames requiring more space than the general query returned.
4. [Clarified window 2 provenance and potential timing interference](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7677641663). A tiny smoke build may have overlapped loaded rows. The environment refused a lower scheduling priority. Held builds after Claude's request until the window closed. No local timed runs. Read [baseline](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7677177447) and [window 2 results](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7678108608).
5. Evaluated [initial recipes](initial.tsv). The mixed policy lost one cell by 92 bytes. Reused the fast policy's pre-existing sample dispersion test to select direct static rANS on diffuse residuals. A coverage assertion failed because the original generators never selected record lanes. Added a distinct periodic-lane case without weakening the assertion. Checked all filters and coder modes. Pinned the [adaptive screen](results.tsv) in b06fc69e before running [nine larger vectors](scale.tsv).
6. Added direct reference-spacing comparisons with output hashes in ed7a51aa. Fixed a Darwin feature macro in 3e56814c after the first driver build failed to expose the RSS field. Use only the successful sibling package **work/native59-phase3-window1**. The earlier unsuffixed output directory is incomplete. Preflight checked six reference-prepared blocks and sampled frame decoding. The additional diagnostic controls below were untimed. One temporary diagnostic driver failed to compile due to a counter's scope, corrected before recording any result.
7. No global workspace files, official queue, release documentation, production dispatch, mirrors, fixtures, notices or tags were edited. No route or legacy retirement decision was made. Main advanced separately through #117 and #149. #151 remains Claude's integration responsibility. Both native qualification/removal and the eight SQLite/GIF dispositions remain mandatory before freeze. Require owner approval before tagging or publishing.

## Results and interpretation

The reference is the smallest of five frozen codec 18 sizes and raw. Candidates include their entire 24-byte envelope with external raw fallback. Neither side includes the common Kolmo wrapper. Measurements are synthetic conformance inputs with exact FNV identity and restored bytes. These are development data, never sealed holdouts.

| Screen | Codec 18 bytes | Candidate bytes | Change | Wins / losses / ties |
|---|---:|---:|---:|---:|
| Phase 2 best of ten, 30 inputs | 517,254 | 557,664 | +7.81% | 8 / 7 / 15 |
| Phase 3 mixed | 517,254 | 497,883 | −3.74% | 14 / 1 / 15 |
| Phase 3 fast | 517,254 | 502,210 | −2.91% | 9 / 6 / 15 |
| Phase 3 adaptive, one recipe | 517,254 | 496,895 | −3.94% | 15 / 0 / 15 |
| Phase 3 per-input minimum | 517,254 | 496,784 | −3.96% | 15 / 0 / 15 |
| Unchanged adaptive, nine larger inputs | 2,723,202 | 2,412,663 | −11.40% | 6 / 2 / 1 |

### Original seven losses

| Input | Reference | Phase 2 | Adaptive | Mechanism |
|---|---:|---:|---:|---|
| text:65535:5 | 8,258 | 11,111 | 8,010 | 36,250 filtered bytes then mixed model |
| text:65536:6 | 7,228 | 10,028 | 7,069 | 31,356 filtered bytes then mixed model |
| text:65537:7 | 6,826 | 9,405 | 6,491 | 28,288 filtered bytes then mixed model |
| binary:100000:9 | 42,038 | 44,040 | 25,344 | Detected 16-byte period, per-lane deltas and static coding |
| lzp:200000:10 | 67,690 | 75,219 | 66,794 | 68,036 filtered bytes then direct rANS |
| text:262143:11 | 25,870 | 37,634 | 25,169 | 120,485 filtered bytes then mixed model |
| text:262144:12 | 25,708 | 36,840 | 24,520 | 116,862 filtered bytes then mixed model |

The new model alone lost every larger text case. Explicit long copies plus the old rank model also lost all five. Combining the two won all five. The binary case accounts for 16,694 of the 20,359 bytes saved. Splitting mixed coding at 16 KiB and 64 KiB cost 1,276 and 216 bytes respectively. Samples added 380 bytes to the mixed aggregate. No latency improvement is assumed.

### New regressions at scale

| Input | Reference | Adaptive | Delta | Identity filter with mixed / fast / old ranks / static rANS |
|---|---:|---:|---:|---|
| runs:1048577:16 | 1,762 | 2,490 | +728 (+41.32%) | 1,475 / 1,858 / 1,524 / 337,898 |
| skew:3000000:20 | 417,480 | 419,634 | +2,154 (+0.52%) | 419,634 / 522,608 / 489,106 / 406,475 |

The run loss comes from choosing copy elimination before sorting. Skewed independent symbols can benefit from static coding even though the sample has many collisions. The separate diagnostic controls called p3_pack with filter 0, coders 0 through 3 and chunk exponent 0. Every control restored exactly. No post-hoc winner is substituted into the fixed screen. A future policy needs evidence on independent data.

## Verification and coordination

- Fused versus doubling including sample ranks passed 29,721 cases per build. The rotation audit checked 3,279 images, 21,324 column/primary pairs and 21,504 sample tuples. Phase 2 packet checks exercised 12,816 layouts and 4,096 masks. Model tests passed 6,786 cases per build, hash ee1bda5e.
- The complete pipeline passed 4,844 trials per optimized and sanitized build, hash 77b99701. The sampled pipeline passed T1 through T16, overlap relocation, complete/partial chunks and invalid samples under optimized, ASan+UBSan and TSan builds. The 128 MiB structured input had a known suffix order. The large inverse also passed at 16 MiB + 1 and 128 MiB. This does not establish all-family large-block coverage.
- Automatic workspace limits at 128 MiB remain 686 MiB encode and 560 MiB decode plus 17 KiB for the sampled option. General ablations may need 784/640 MiB. Excludes caller buffers, stacks, worker creation and process overhead.
- Window 2 tested **Phase 2**. All 552 runs restored. Only six of 46 timing cells were usable. On the 32 MiB tar case, native forward and inverse took 4.19× and 19.95× the reference time. The 128 MiB tar inverse took 18.10×. These motivate the samples and fused transform. Phase 3 timing remains pending.
- Package p3-native and p3-native-aa SHA-256 7520571885264c0fc43cc1596eed0262762c6620dae4bef3a84ea42162a3a4cb. Manifest SHA-256 e9af46ea8e593339dea200f7bd1dfb6b1023031d3968f9a70ac87590a419c1dc. Both package copies passed untimed preflight. Six additional reference-prepared inputs at 1 KiB and 1 MiB covered zero, periodic and random. T1 forward and T1/T4/T10 inverse agreed on SHA-256 over column and rows including primary. Sampled frame prep and T1/T4/T10 decode also passed.

### Reproduction

Only when Claude's exclusive queue is idle. Run from this folder. Compare stdout files with the preserved results. Reference vector extraction uses the parent checkout by default.

```sh
./audit/check.sh
./review/check.sh
./sort/check.sh
./model/check.sh full
TSAN=1 ./chains/check.sh --parallel --large
TSAN=1 ./sample_check.sh --large
./check.sh
./compare.sh > /tmp/p3-reproduced.tsv
cmp /tmp/p3-reproduced.tsv results.tsv
./scale.sh > /tmp/p3-scale.tsv
cmp /tmp/p3-scale.tsv scale.tsv
```

## Astra Light continuation

Continue from the latest verified Phase 3 documentation checkpoint on codex/native-independence-integration in work/native59. Read this file and the latest #57 handoff. Verify the package provenance at 3e56814c. Use the idle queue only for untimed validation and leave all timed runs to Claude. Reproduce the two TSVs, collect independent held-out cases, check x86-64 against arm64 and review measured RSS and paired timings by case. Keep the two large losses and every flagged cell visible. Preserve both release gates and every branch. Report evidence before any new modelling, shared edits or production decision. No tagging or publication.
