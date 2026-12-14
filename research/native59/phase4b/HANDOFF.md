# Private Mac handoff

Begin on a fresh checkout based on 8e2d15029a09eebb9060f473a774c944774304c8. The incremental bundle requires only that public base. Verify the transferred file's SHA-256, then use git bundle verify and inspect its head. Keep the existing native59, p4lead, p4routes and queue packages intact. No direct application to main.

```sh
git bundle verify "$BUNDLE"
git bundle list-heads "$BUNDLE"
git fetch "$BUNDLE" refs/heads/codex/phase4b-linux
git worktree add --detach ../p4b-review FETCH_HEAD
cd ../p4b-review/research/native59/phase4b
python3 verify.py
```

A review copy can also be reconstructed by applying the supplied research-only patch to that exact base. Do not apply the patch on top of the imported bundle. The code is self-contained relative to main. Do not substitute this branch for de576c84. Read the latest [#57](https://github.com/adnaneben/kolmo/issues/57) and confirm the exclusive queue is idle before running untimed checks. Verify the exact source, recompile locally, run the derived-free candidate and cross-read archived fixtures. No Mac binaries are included.

## Suggested independent review

1. Check the recursive suffix placement, row-zero convention, wrapped-rank recovery and fallback for frequent symbols. Compare the single-symbol inverse to N4 on the same column, ranks and buffers. Inspect both valid and refused frames.
2. Test portable transfer of the direct-runs and static paths into the original guarded N4 envelope using its CRC and arena queries. Keep policy selection independent of reference bytes. Require all previous panels plus genuinely independent text, binaries and tar. Keep the repeated losses, all declines and every overhead cost.
3. Review the proposed [#149 graph note](baseline.patch) and the two main-based route experiments independently of the original SQLite/GIF overlays. Do not change notices or retire the BZip2 sorter on this evidence.
4. Revisit #150 with actual multi-block RSS and scratch admission. Physical AMD/Intel, hosted checks and the Mac remain independent. Both freeze gates remain active. No release, tag, branch publication, production changes or spending.

## Adapter for Claude's exclusive queue

The preflight builds a worker and identical A/A copy under build/p4b. It performs no measurement. Check all six SHA-256 values on the mixed.bin fixture. Freeze the tested binary, source, inputs, build flags and manifests before scheduling. Use a separate fresh frame for every policy and input. Do not schedule this adapter automatically.

```sh
sh preflight.sh | cmp - evidence/preflight.sha
bin=../../../build/p4b/worker
"$bin" prep enc 4 1 "$raw" "$fresh_frame"
"$bin-aa" check enc 4 4 "$raw" "$fresh_frame"
"$bin" check dec 4 10 "$raw" "$fresh_frame"
```

Policies 0/1 force 1/4 MiB block BWT, 2 selects before sorting, 3 adds causal copies, 4 adds residuals and the diffuse shortcut, and 5 adds the unproven mean. Only Claude may substitute run for check inside the locked queue. Frame identity and exact restoration are always required. The adapter excludes input loading and post-verification from wall and CPU, measures allocations and crew launch within the call, and reports cumulative process peak RSS. For decode the raw input remains resident as the verification oracle. Never report raw-capped frame sizes as actual emitted lengths. Use paired comparisons including the Mac guarded and striped builds, codec 18, shuffled fixed inputs, rotating arms, at least five rounds, A/A controls and the shared load rules. Do not infer production throughput from the Linux preflight.

## Continuation prompt

> Resume Kolmo Phase 4B from the private codex/phase4b-linux review worktree and Mac work/p4lead at de576c84. Read #57 through the latest comment, the P4B handoff, original Phase 4 evidence and Claude's raw §52–57 rows. Verify the six preflight digests. Keep the N4 and P4B1 formats distinct. Independently reproduce the two synthetic wins, investigate the nine repository losses, and test only the isolated run/static improvements in the guarded build. Keep both SQLite/GIF controls and review tagged failures and peak memory. Coordinate any timing solely with Claude on #57. No public push, release, tags or gate changes.
