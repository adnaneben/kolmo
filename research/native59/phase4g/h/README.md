# H decode experiments on generated development inputs

**Research only.** Keep H outside bounded mode. No production change, format
assignment, holdout, clock, measured speedup or RSS claim. G's diffuse raw
shortcut stays rejected. The two-encoder portfolio belongs to a separate
size-only study. Nothing here replaces historical §58/§59 observations.

## Observed deltas

[Eight generated inputs](panel.py) exercise short, noisy, smooth and
printable or padded data. Five take MIX. This is a development set, with
no generalization claim. Of 256 rows across four requested teams, 248
restored exactly and eight recorded codec 18 declines. All emitted bytes
were invariant across team requests. A and A2 matched. Both overlays
matched H byte for byte. The T1 and T2 rows also reproduce the first
panel on the detached development worktree. Use T1 alone to count bytes and work.

| Scope | A or A2 | H or either overlay | Safe without MIX | Main −9 | Codec 18 |
|---|---:|---:|---:|---:|---:|
| Six accepted by codec 18 | 266,084 | 266,863 | 266,084 | 265,220 | 268,122 |
| All eight, raw price on codec 18 declines only | 298,902 | 299,681 | 298,902 | 298,102 | 300,900 |

Codec 18 declined tiny and noise, 32,778 raw bytes. The two declined
cases are excluded from the first row for every arm. Main beat H by
1,579 bytes across all eight. H's gains over safe without MIX on spaces
(102 B), ascii (411 B) and log (2,096 B) were outweighed by losses on
padded (580 B) and tokens (2,808 B). The other three were ties. The
no_mix control calls the same safe planner with model permission
disabled. It avoids all five MIX decodes at the cost of those three
regressions. No threshold was fit to these observations. On noise the
4,096-position sample plus 512 probe bytes still triggers a policy 4
attempt, then raw storage. No shortcut reinstated.

| Five MIX decodes at T1 | Original H | Compact | Sparse |
|---|---:|---:|---:|
| Largest model allocation, B | 44,047,362 | 27,705,890 | 27,705,890 |
| Scatter calls, including setup | 10,214,627 | 6,345,091 | 6,345,091 |
| Count-derived features | 38,912,960 | 38,912,960 | 27,498,016 |
| Products in dot sums | 42,804,256 | 42,804,256 | 31,389,312 |
| Learning step products | 42,804,256 | 42,804,256 | 31,389,312 |
| Interval splits | 3,891,296 | 3,891,296 | 3,891,296 |
| Count observations | 38,912,960 | 38,912,960 | 38,912,960 |

The largest model request fell by 16,341,472 B (37.1%). This still
leaves over 27 MB on tokens where A's P4B1 decoder reports zero heap.
The smallest reduction was 14,816 B on spaces. Sparse skipped four
terms for each of 2,853,736 visits to fresh pages. Both overlays
retained all 2,853,704 tag changes. On log, sparse removed only
863,152 of 6,398,744 terms. There is no evidence yet that the indirect
loops pay for themselves.

[Sanitizer audit](audit.log) passed all eight table sizes, with 500
malformed cases including 212 resealed cases and 24 injected allocation
failures per build. Each build produced the identical counted stream
of inputs, M4C1 frames and restores. This coverage is finite and
excludes full-container sanitizer testing.

## What changes

Only the M4C1 unit in H changes. [Compact](compact.patch) uses
[compact.h](compact.h). [Sparse](sparse.patch) adds a second change on top.
Both leave P4X1 framing, the safe selector, P4B1, the match predictor,
the ten models, CRC checks and online learning rule intact. H always uses
the full frame backend plus f4_safe_plan(x,n,1). A and its duplicate use
the reference backend with policy 4.

* **Compact**. At each nibble boundary the prefix is 1 or 16 through 31.
  Bank 0 always has key zero. Banks 1, 8 and 9 have a one-byte key. The
  other six retain their old capacity s (1,024 to 131,072). For all 4,352
  key/prefix pairs, assign one dense ID to each *original hash slot*.
  Retain each original 16-bit tag. Equal slots still alias even when tags
  differ and separate banks still own disjoint pages. First visits,
  evictions, support and count decay therefore have the same semantics.
  The 17 slots for key zero are distinct even at the smallest s. The
  temporary mapping uses the first s words of the zeroed 4s-word predictor
  table and clears them before prediction. No persistent state.
* **Sparse**. If both root counts are zero, this page is fresh. The first
  observation makes their sum positive, and saturation never returns it
  to zero. Four successive path positions have different depths. A fresh
  page supplies four zero log-ratio features even while receiving the
  usual four observations. Skip those features, their dot products and
  zero learning steps. Retain the independent prediction feature. Weight
  bounds already hold, hence skipping a zero adjustment is exact.

At 32 B per page the original bank area is 320s bytes. Compact needs
32 × (17 + 3 × min(s,4352) + 6s) bytes plus a 17,408-byte lookup.
Both retain 16s match bytes and the learner. At H's eligible minimum
of 4,096 bytes, setup costs 4,352 hash evaluations and an additional
4s-byte clear. It removes eight hash calls per raw byte. On forced
standalone streams below 544 bytes, setup *increases* hash calls.
A tighter heap request can still touch more physical pages because
calloc may be lazy. The extra lookups, sparse index loads and variable
loop bounds may also cost more cycles.

## Dependencies and limits

The decoder pays for each interval split before choosing the next path
bit. Previous bits determine the prefix, counts, predictor history, next
model indices and weights. The second nibble depends on the first. These
single-stream dependencies survive both changes. The 11 signed feature
products within a bit are independent, as are the weight updates after
the error is known. A dense SIMD reduction could handle eight plus three
lanes with 32-bit products and sums. Even 11 × 16,384 × 512 is below
INT32_MAX. Updates need signed division toward zero and saturation,
and indirect tree loads remain. Sparse indexing may lose that opportunity.
Neither variant introduces SIMD intrinsics.

Parallel independent frames require separate state and memory admission.
Resetting one model mid-stream for multiple entropy lanes changes both
probabilities and bytes, requires signalling and risks ratio loss. The panel
requests T1, T2, T4 and T10 at both public entries. The M4C1 functions
take no team parameter, effectively clamping all MIX calls to one lane.
Every input here fits a single P4B1 job. Main and codec 18 receive the
requested team size, with actual occupancy unmeasured. These are
determinism checks. No hardware counter, scaling, cache-miss or
throughput result follows from source-level counts.

## Replay and evidence boundaries

Use an idle development host, one job at a time, from the repository
root. All workloads must run under the existing quiet-window guard.
Stop on any guard failure. Use absolute scratch paths. Do not enable
Python assertion stripping.

```sh
set -eu
h=research/native59/phase4g/h
g=research/native59/phase4cdef/guard.py
d=$(mktemp -d /tmp/kolmo-h4g-XXXXXXXX)
python3 -B "$g" sh "$h/base.sh" "$d"
python3 -B "$g" sh "$h/build.sh" "$d"
python3 -B "$g" python3 -B "$h/panel.py" "$d" > "$d/panel.csv"
python3 -B "$g" sh "$h/audit.sh" "$d" > "$d/audit.log" 2>&1
python3 -B "$g" cmp "$d/panel.csv" "$h/panel.csv"
python3 -B "$g" cmp "$d/audit.log" "$h/audit.log"
```

Source is d9377d62c257d17ee9b3543ee85c5547af50005c for P4X1 plus
the [local overlays](compact.patch) integrated at 0a2759e8. [base.sh](base.sh) builds a separate stock library
from 8e2d15029a09eebb9060f473a774c944774304c8 for main level 9
and codec 18 defaults. Darwin arm64, Apple Clang 21.0.0, Python 3.15.2.
The [control](control.c) and [P4X1 worker](worker.c) use the same 2n+1024
capacity after checking the usual bounds, exact n restored bytes, end
canaries and per-process Mac background QoS on the calling thread.
Compiler and worker thread priorities are unverified. Every successful
row requires byte comparison and separate SHA-256 of source and restored
data. A2 is a copy of A. Original P4X1 full reader checks both overlays.
The shipping controls use their corresponding stock readers.

[panel.csv](panel.csv) lists full frame lengths including the 20-byte
research envelope, shipping containers, or bare codec 18 blocks. A decline
has no frame, restoration or hash. The raw price for that case is n only
when explicitly stated. Services differ. Count each input only once. Blank
counters indicate no instrumented MIX decode. Heap columns are queried
scratch reservations excluding caller buffers, stack, allocator and
runtime. [probe.py](probe.py) instruments separate builds, counting calls
or scalar loop iterations in the real MIX decode. The model heap column
is the single calloc request. Feature, dot and step counts overlap and
must not be summed into an instruction estimate. [audit.c](audit.c)
intercepts actual allocations via the existing M4C1 self-test helpers,
checks the key map, exact/short capacities, malformed and resealed frames
and allocation failures. ASan and UBSan apply to those model tests only.
No external codec, dataset, pre-trained weights or new dependency.
