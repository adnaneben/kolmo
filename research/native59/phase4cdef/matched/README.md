# Matched H, main and codec 18 · §59

**Phase 5 no-go.** [Claude's line 216](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7713663077) is complete. It supersedes the timing-pending entries in the earlier [decision](../paired/README.md) and [handoff](../HANDOFF.md). Keep gate 1 satisfied with eight exclusions and gate 2 open. No new timing request. [§58](../s58/README.md) remains separate. The [portfolio](../portfolio/README.md) remains size-only. G stays rejected for losing 1,045,500 bytes on the offset-copy trailer.

## What changed

The eight exposed cases measure a specific service. H is an experimental P4X1 frame, M is main 8e2d1502 level 9 one-shot buffer compression, and C is standalone codec 18 with externally supplied original size. All H/M and H/C figures below are medians of paired elapsed-time ratios at T1. Values above one take longer. A dash marks the codec 18 random decline before scheduling. An asterisk marks an interval with a median below 1 ms in H or either relevant control. Do not score those intervals.

| Input | H − M bytes | H/M encode | H/M decode | H − C bytes | H/C encode | H/C decode |
|---|---:|---:|---:|---:|---:|---:|
| runs | −835 | 0.135* | 0.167* | −783 | 0.789* | 0.176* |
| skew | −11,142 | 0.135 | 0.045 | −11,090 | 0.143 | 0.046 |
| random | −32 | 1.642 | 1.015* | — | — | — |
| code.x86 | +58,581 | 0.175 | 3.999 | +23,024 | 1.683 | 0.853 |
| events.jsonl | +1,236 | 5.946 | 20.472 | −2,758 | 11.928 | 16.174 |
| gray-big.pgm | +24,798 | 0.011 | 0.020* | +10,401 | 0.067 | 0.021* |
| src.tar | −21,054 | 1.309 | 13.975 | −21,002 | 13.046 | 13.929 |
| offset-copy trailer | −10,248 | 0.018 | 0.063 | −15,097 | 0.038 | 0.016 |

H totals **4,010,673 bytes vs 3,969,369** across all eight, 41,304 bytes above main (+1.04%). The largest loss is code.x86. On the seven C-eligible cases H totals 2,962,077 vs C 2,979,382 (−17,305) and M 2,920,741 (+41,336). Random's 32-byte difference is framing. No raw-store timing substitutes for a declined codec. The trailer wins here coexist with H decoding slower than both A controls on 15/15 observations in §58. Retain the [other regressions](../REGRESSIONS.md), including Phase 3 runs and skew, even when H recovers the loss.

- Events is larger than M and takes 20.47× M's decode time, the worst slowdown. At T1 its peak RSS ratios against M are 2.59× encode and 3.48× decode (+12.03 and +14.08 MiB). The corresponding C ratios are 3.76× and 3.66×.
- Tar saves 2.91% versus main. T1 encoding uses 0.53× M's RSS but decoding uses 1.70× (+19.86 MiB). T4/T10 encoding takes 2.32×/2.20× M's time, decoding 15.59×/15.33×. Tar encode against C peaks at 14.27× elapsed at T4. Tar and events both breach the 4 MiB slack and 1.10× RSS screen at T1/4/10. Code.x86 T1 decode reaches 1.85× M's RSS but stays below the absolute 4 MiB threshold.
- The T1 ratio of summed encode and decode intervals is 9.30× M on events and 2.42× on tar. Independently recorded process wall includes launch, I/O and verification. On events the T1 process ratios are 2.37×/1.90× M, and on tar 2.36×/9.52×. Neither quantity establishes production request latency.
- Across all 12 H input/direction groups above the 1 ms floor, H's paired T1 time divided by T4 time spans 0.968–1.021 and T1/T10 spans 0.991–1.021. No convincing thread scaling. Preserve the remaining four groups.

## Audit and limits

[Per-phase results](phases.csv) · [combined intervals](combined.csv) · [scaling](scaling.csv) · [sizes and SHA-256](../paired/cells.tsv) · [rules](../../../../docs/ACCEPTANCE.md)

The locked Apple M5 session ran 23:49:06–23:55:43 Riyadh on 14 December 2026. The first recorded cell was at 23:52:49. All 1,140 original per-cell outputs and restores, 76 untimed checks and 23 prepared frames verified. The maximum before/after 1-minute load was 3.88. The audit checks the 229 source hashes, pinned package and twin binaries, raw and prepared SHA-256, decoded equality flags, per-cell FNV and length, and the exact order from seed 260519. Each of 48 input/thread/direction groups ran five rounds in three to five distinct orders. The original rows digest is `cff785b426a74f6bf40c189543c3d5c98b8f4f941b9f37546e966c30a430784b`. No new codec run is needed.

36 groups have all participating arms at or above the 1 ms floor. Per comparator, 18 M comparisons favor H, 18 favor M, and 12 are short. Against C the counts are 18, 15 and 9. Each direction uses the median of within-round ratios against each twin. A directional label requires agreement against both controls beyond the maximum absolute deviation of any single twin/control ratio from one. A short flag takes precedence. These labels describe observations only. Even though the median twin ratios remain close, a skew T10 decode control pair deviated by 82.27%. Keep this outlier. Time and CPU comparisons are for the pinned binaries only. Peak resident bytes include process overhead and verification buffers. The [resource limits](../resources/README.md), physical concurrency, end-to-end latency, instructions, real architecture matrix, sealed independent validation, stacking, provenance, exact distributions and final acceptance remain open.

Recompute from the research worktree using the locked evidence directory as RUN and the unchanged comparison directory as PANEL. The output directory must be fresh. The checks stay outside the timed path.

```sh
set -eu
p=research/native59/phase4cdef
out=$(mktemp -d)
python3 "$p/guard.py" python3 -B "$p/matched/audit.py" "$RUN" "$PANEL" "$out"
for part in phases combined scaling; do cmp "$out/$part.csv" "$p/matched/$part.csv"; done
```

## Next instruction

```text
Resume Kolmo 0.0.3 from codex/p4-k-research. Verify the latest #57 ownership, #157 and the follow-up draft, branch hashes and new deltas first. Read research/native59/phase4cdef/matched/README.md, the isolated K experiments and docs/ACCEPTANCE.md. Treat §58 and §59 as complete on exposed inputs. Do not requeue or pool them. Preserve all losses, packages 189f6373 and 26f05d49, readers, licence notices and the independent holdout. Only Claude may run or schedule Mac timing. Continue untimed research on unclaimed #150 admission, memory and compatibility gaps. Keep G rejected and the two-encoder portfolio size-only. Require fresh sealed validation, physical architecture evidence and all acceptance checks. Record material evidence and status on #57. No promotion, freeze, main merge, release, paid resources or publication.
```
