# phase4j: Claude's performance work on Codex's P4B1 (started 2026-12-17)

phase4j is where Claude improves the speed (and later the size) of Codex's Phase 4B research codec **P4B1**
(`research/native59/phase4b`, commit `e998066d`), in the native codec performance programme of 2026-12-17. Goal set by
the owner: beat the stock codec 18, bsc and bzip3. Codex's phase folders (`phase4b` .. `phase4i4bc`) are sealed and
are not edited; everything needed is copied forward here. Every copied file starts with a comment naming its source
file and commit, and every change inside carries a `CLAUDE 2026-12-17:` comment saying what changed and why.
`CHANGES.md` lists each change with its reason and before/after numbers.

## Lane A (this commit): same bytes, faster

The frames are **byte-identical** to P4B1's (same `P4B1` header, same blocks, same modes, same bits); only the
work needed to produce and read them is smaller.

| file | from | status |
|---|---|---|
| `transform.h`, `frame.h`, `inverse.c` | phase4b, unchanged | copies |
| `frame.c` | phase4b | calls the faster run coder; heap bound counts the sorter's second bitmap; passes the acceptance cap to the prefilter |
| `sort.c` | phase4b `sort.c` via the probe `sort_fast.c` | C1-C5: same suffix order, about half the instructions |
| `runs.h` | phase4b `runs.h` via the probe `runs_fast.h` | R1-R5 (+ SSE2 and scalar paths): same bytes, 30-50% fewer instructions |
| `copy.h` | phase4b | C6 rolling hash, C7 early stop: same bytes and verdicts |
| `equiv_test.c` | new | randomized equivalence test against phase4b's sorter, run coder and prefilter |
| `heap_check.c` | new | heap-bound check for macOS (Codex's `heap_probe.c` needs GNU ld `--wrap`) |
| `panel_cmp.sh` | new | whole-frame `cmp` against the P4B1 binary on panel files, then decode with both |
| `build.sh` | new | builds and runs all checks into `build/p4j/` |

Build switch: `-DP4J_SCALAR` forces the portable scalar path of `runs.h` (no NEON, no SSE2). The bytes are the same
on every path.

Checks (`sh research/native59/phase4j/build.sh`, from the repository root):

- `equiv`: `equiv_test` natively (NEON), with `-DP4J_SCALAR`, under `-fsanitize=address,undefined` (both paths), and as
  x86-64 binaries (SSE2 and scalar; run under Rosetta on an arm64 Mac);
- `suite`: Codex's `phase4b/frame_test.c` linked against phase4j; its frame rows must equal Codex's committed evidence
  `phase4b/evidence/final-threads.csv` (native and scalar);
- `ttest`: Codex's `phase4b/transform_test.c` (exhaustive binary strings) against phase4j's sorter;
- `heap`: `frame_test.c -DCHECK_HEAP` with `heap_check.c`: every frame's codec heap stays within `b4_*_heap()`;
- `cli`: the bench command-line binaries (`bench/wrappers/p4b1.c` + `kwrap.h` compiled against phase4j).

The lane report, with exact commands and results, is
`Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/lanes/A.md` (outside the repository).

## Lane B: choose the block mode by trial (policy `B4_TRIAL` = 6)

A new encoder policy; the frame format and the decoder are unchanged, and Codex's original P4B1 decoder decodes its
frames. Policies 0-5 still give P4B1's bytes exactly. Over the 30 panel files: output -13.6% against policy 4
(97,554,842 -> 84,244,234 B), encode instructions -1.5%, decode instructions +9.2% (blocks moved from KRANS to the
column). Details and numbers: `CHANGES.md` (lane B); report `.../native-perf-20261217/lanes/B.md`.

| file | status |
|---|---|
| `frame.c` | `trial()` (sampled), `exact_trial()` (B4, blocks <= 128 KiB), `copy_pays()` (B2), the `flat` store (B1), the `B4_TRIAL` heap bound |
| `copy.h` | `reduce_until()`: the prefix stop (B3); `reduce()` unchanged in behaviour |
| `frame.h` | `B4_TRIAL` = 6 |
| `cli.c` | new: command-line adapter for the bench shell `kwrap.h`, default policy `B4_TRIAL` (binary `p4j-b`) |
| `equiv_test.c` | part 4: `B4_TRIAL` frames decoded by Codex's phase4b decoder, thread independence, heap budget |
| `trial_heap.c` | new: measured heap of `B4_TRIAL` within `b4_encode_heap()` |
| `panel_cross.sh` | new: every frame of a binary decoded by a reference binary (Codex's p4b1) on the panel |
| `probes-b/` | research probes that informed the design (`mode_oracle`, `sample_probe`, `split_probe`, `prefix_probe`, `trial_probe`); not part of the codec |

Nothing here links a libsais- or libbsc-derived file. Research code: not wired into Kolmo, no codec id.

## Lane C: large blocks and a multi-lane inverse (policy `B4_P4J` = 7, frame P4J1)

A new frame, `FORMAT.md`: one block up to 32 MiB (else equal blocks of at most 32 MiB), 32-bit entry fields, 1/8/16
sampled rows per column block and an inverse that walks all of them interleaved (also with one thread). Mode choice is
lane B's trial. Policies 0-6 are unchanged (P4B1 bytes). Over the 30 panel files against lane B: output -2.05%
(84,244,234 -> 82,513,660 B), encode +1.7% and decode -0.2% instructions; encode peak at or below codec 18 on every
file. Details: `CHANGES.md` (lane C); report `.../native-perf-20261217/lanes/C.md`.

| file | status |
|---|---|
| `FORMAT.md` | new: the P4J1 layout, checks, overhead, memory, threads |
| `frame.c` | P4J1 encoder (`encode_column_j`, `pack_j`), decoder (`prepare_j`, `invert`), bounds; P4B1 paths unchanged |
| `sort.c` | `b4_forward_col()`, rows for any step, C8 (bucket array freed during recursion) |
| `inverse.c` | `chains()`: up to 16 interleaved chains per task |
| `runs.h` | run lengths capped at 2^23-1 (longer runs split; decoder unchanged) |
| `cli.c` | default `B4_P4J` (binary `p4j-c`); `-DP4J_CLI_POLICY=6` gives `p4j-b` |
| `equiv_test.c` | part 5: P4J1 frames, sampled rows, damaged frames, real-size inputs; test-scale twin builds |
| `damage_test.c` | new: flipped and cut P4J1 frames of real files refused (ASan+UBSan) |
| `trial_heap.c` | also `B4_P4J` encode and decode bounds |
| `panel_threads.sh` | new: frames identical at several thread counts, decoded at each |
