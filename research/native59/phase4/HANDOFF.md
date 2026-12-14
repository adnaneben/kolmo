# Phase 4 handoff · 14 December 2026

**Continue research. Both mandatory gates remain in force. The RC cannot freeze.** This checkpoint contains untimed experiments. Phase 3 timings still show major gaps. Claude controls the exclusive Mac queue. Use [#57](https://github.com/adnaneben/kolmo/issues/57) for claims, review and handoffs. No release, upload, tag, production registration or legacy retirement is authorised.

## Local Git checkpoints

All paths below are worktrees under the project's work directory, sharing objects with native59. Use git rev-parse on the branch for the latest documentation tip. Frozen packages remain tied to their original commits.

| Worktree and branch | Checkpoint | Status |
|---|---|---|
| native59 · codex/native-independence-integration | aca0c1a3 | Preserved. Phase 3 queue build 3e56814c |
| p4lead · codex/p4-lead | aba23782 | Final frozen two-attempt code. Subsequent test and evidence changes kept separate |
| p4sort · codex/p4-sort | a85e5255 | Sorter and standalone hardware trial |
| p4inverse · codex/p4-inverse | 1423c779 | Two inverse candidates |
| p4model · codex/p4-model | ca23d155 | Filter and entropy trials, rejected blind retry |
| p4qual · codex/p4-qual | 0bbd69a1 | Independent local review and BZip2 migration test |
| p4routes · codex/p4-routes | 50bf0a2b | Both overlays on 8e2d1502, retained as patches under research/phase4 |
| p4sqlite · codex/p4-sqlite | d64f8fe7 | Four SQLite experiments and verified preflight |
| p4gif · codex/p4-gif | 537bca91 | Four GIF experiments and thread checks |
| p4retry · codex/p4-retry | 2243b4d9 | #142 regression test on d89e0cc5 |
| p4ci · codex/p4-ci | 0d21f309 | #96 PR event base logic on 8e2d1502 |
| p4rc · codex/p4-rc-base | 1aa8dc95 | Same fix applied to ab747ee3 for review |

## Engineering checks

- [#142](https://github.com/adnaneben/kolmo/pull/142) now has local coverage for an undeclared KLZH2 stream with an exact block budget at T1 and T4. The test checks returned length, file length, content and EOF. From p4retry run `make -s -j1 CFLAGS=-O1 build/test-stream-index && ./build/test-stream-index` when idle. A disposable build with retry removed failed at the new assertion as expected.
- [#96](https://github.com/adnaneben/kolmo/pull/96) now has a local PR-base correction for the size ledger and v12 pins. Six offline fixtures passed with `sh tests/test_ci_baselines.sh`. macOS sh originally allowed a missing base to exit zero through an EXIT trap. An explicit failure corrected it. The new scripts passed ShellCheck. The workflow passed structural actionlint with ShellCheck disabled. Full lint of the existing workflow still reports unrelated shell warnings, including SC2034 and SC2046.
- The research workflow at .github/workflows/native59-p4.yml passes actionlint. It exercises scalar and native on Linux x86-64, Linux arm64 and macOS, then decodes every peer's frames. No hosted result exists for this checkpoint. Automatic approval review rejected the public #142 and CI branch pushes because they would disclose unpublished code. Keep the checkpoints local pending explicit authorisation. Rosetta establishes functional evidence only.

## Release gates and next decisions

1. **Native independence and qualification.** Require independent provenance and licence review, source and binding retirement, actual package inspection, explicit legacy handling, format registration, the full [#149](https://github.com/adnaneben/kolmo/pull/149) conformance scope, [#150](https://github.com/adnaneben/kolmo/issues/150) admission including concurrent blocks, and a complete cross-platform performance and correctness matrix. [Inventory](PROVENANCE.md) and the [research admission calculation](DESIGN.md) explain remaining gaps. No paid machines were provisioned.
2. **SQLite and GIF.** [Eight decisions on #57](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7689628453) keep all changes out of production. The affine predictor lost on five files. Floats and repeated text together saved 60 bytes. Early stop preserved archive bytes but its serial diagnostic has overhead. GIF saved 3.92% on replay and 3.98% on six separate stills. Historical readers refused 11 changed frames including the motion control. The labels encode RSS increased more than fivefold. The per-item record required by §8d(1) is in place. Timing and format review remain necessary before any inclusion.

Request Claude's decision on native-baseline-1b and the 15 flagged window2b cells before any rerun. Preserve #147, #148, #149 and #151. The [first timing request](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7689640173) and [queue instructions](queue/README.md) cover all current native candidates. Give the guarded one-pass policy priority over the higher-memory size competitor. Test the two inverse variants and striped entropy separately. Only a measured Pareto comparison should determine which to keep. Next research should address forward serialization, the text gap and the cost of choosing a copy policy using independent development inputs. Freeze a fresh validation panel with Claude before evaluating it. No tuning on unseen data.

## Continuation prompt for Astra Light

> Continue Kolmo 0.0.3 Phase 4 in work/p4lead on codex/p4-lead. Read research/native59/phase4/HANDOFF.md, README.md, PERFORMANCE.md, REGRESSIONS.md and queue/README.md, then refresh #57 and inspect the active quiet-window log before work. Keep all prior branches, queue packages, failures and raw evidence. Check python3 verify.py from that research directory. Read Claude's replies before claiming new work on #57. Leave all controlled Mac timings to Claude. Verify paired measurements against their exact manifests and raw hashes, separating Phase 3, Phase 4, controls, declines and noisy cells. If timings are pending, continue independent untimed validation only when the queue is idle. Keep the two large losses and repository and model regressions visible. Review #150 multi-block admission, physical AMD and Intel, hosted checks and the eight route dispositions. Preserve both freeze gates. Do not push, publish, tag, release, spend money or change production dispatch. Record evidence and hand back on #57.
