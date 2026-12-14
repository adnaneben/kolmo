# Codec 18 capacity and allocation review · #150

**Keep [#150](https://github.com/adnaneben/kolmo/issues/150) open.** Even the default encoder requested more simultaneously live storage in two stages than its codec-only governor estimate. The optional static retry has a separate determinism problem. Keep it disabled. This check changes no production code, archived frame, parameter or notice.

## Reproduce

Use a checkout containing pinned main `8e2d15029a09eebb9060f473a774c944774304c8`. From the integration root while the Mac queue is idle, run the following. On Linux launch the commands at nice 19.

```sh
set -eu
p=research/native59/phase4cdef
d=$p/codec18-cap
out=$(mktemp)
trap 'rm -f "$out"' EXIT
python3 "$p/guard.py" python3 -B "$d/replay.py" > "$out"
cmp "$out" "$d/capacity.csv"
```

[Recorded output](capacity.csv) uses Apple arm64, Apple Clang 21 and a background QoS Python caller. The replay checks the relevant source paths against main, compiles the existing [codec](../../../../src/codecs/bwt_stream.c) and [QLFC](../../../../src/algo/qlfc.c) with the [allocation probe](probe.c) and uses Kolmo's [input generators](../../../../tests/independence/inputs.c). Only the probe translation unit uses strict warnings. Applying them to the unmodified sorter initially failed on existing unused parameters. No timings, RSS samples or holdout inputs.

The earlier [baseline](../../../../docs/independence/BASELINE.md) allowed an alternative stream at one byte short. Here we pin the actual alternatives and test exact capacity, the workspace switch, a static allocation refusal and simultaneous live requests. These are diagnostic witnesses selected after exploring generated data, not estimates of failure frequency. All 73 positive returns decoded byte-for-byte. The other 24 calls returned the expected −3 decline. Output guards were checked throughout.

## Capacity, choice and retry failure

The `static_pct` column uses 0 for the shipping adaptive default, 1 for an opt-in adaptive-to-static retry and −1 as a harness label for forcing the static coder. Successful byte counts are codec payloads only. The results below agree at T1, T4 and T10.

| Generated witness | Default | Opt-in wider slot | Opt-in tight slot |
|---|---:|---:|---|
| lzp:65549:34 | 64,666 B | 65,234 B static | 65,233 B capacity returns 64,666 B adaptive |
| runs:16397:118 | 140 B | 138 B static | 138 or 139 B capacity declines. 140 B capacity succeeds with 138 B |

The first stream changes even when **both calls succeed**. In the second case the initial adaptive result has to fit before the smaller static choice can be attempted. With generous capacity, failing just the optional retry allocation also switched both examples to the adaptive bytes. Every successful default call for each witness produced identical bytes. No claim of a default output mismatch follows.

[The wrapper](../../../../src/codecs/bwt.c) passes [KOLMO_BWT_DEFAULTS](../../../../src/codecs/bwt_stream.h), with the static fallback off. The registry bound of n + 1,088 is five bytes below the n + 1,093 in-place threshold. At the registry bound and one byte below that threshold, both default witnesses added n + 64 working bytes over the in-place path. This is a workspace discontinuity. The registry bound still fits the payload.

Actual paths differ. [Block slots](../../../../src/core/blocks.c) include transform slack, the larger codec bound and another 1,088 bytes before metadata deductions. Direct, alternative, sampled and [parallel trials](../../../../src/core/trials.c) pass the slot or remaining capacity. [Graph leaves](../../../../src/transforms/graph.c) may use n + floor(n/8) + 1,024 or pass their sub-leaf capacity. These internal slots are separate from public file output limits. No CLI failure has been established.

## A new default-path lower bound

Take 16 MiB of deterministic random data, seed 81, retaining the low four bits of every byte. The default T10 encoder kept all 16 MiB after the LZP stage, emitted 8,413,698 B and restored every byte. Live malloc requests in the two instrumented units peaked at **110,783,572 B**. The [codec estimate](../../../../src/core/memneed.c) of 6n + 8 MiB gives **109,051,904 B**, short by 1,731,668 B. The wide slot avoided a separate work copy. The measurement excludes input and output slots, LZP internals, sorter internals, runtime, threads, allocator overhead and other callers. It does not measure resident or peak physical memory. A block reservation includes additional allowances, so this alone does not establish that a particular CLI memory limit is exceeded.

For no LZP shrink and k > 1 QLFC blocks, the following allocations coexist while coding. The suffix array is retained as the QLFC destination. There are w = min(T,k) model and block-buffer pairs, even if fewer threads eventually start. Model size on this build is 2,528,340 B. The largest split is at least ceil(n/k).

```text
stage floor = (4n + 4) + (n + 64k) + w × (sizeof(qlfc_model) + ceil(n/k))
```

At 16 MiB and T10, k = w = 4, so the floor is 110,776,916 B. At 32 MiB and T10, k = w = 8, giving **221,553,828 B** versus 209,715,200 B declared. The latter is an algebraic lower bound for that condition, separate from the old baseline's 216.5 MiB resident observation. Never use this floor as an admission ceiling. Uneven splits increase the maximum buffer.

Before relying on an interim encoder declaration, reserve the actual transformed input, charge any separate work copy, and bound all simultaneously live stages including worker-local largest buffers and concurrent trials. One candidate is to size output scratch per split and reuse worker allocations within a hard budget. Keep frame and worker choices independent of available memory. If a future optional retry is enabled, choose at a fixed internal capacity and refuse insufficient resources if the same bytes cannot be preserved. Do not lower decoder declarations from an average. Physical peaks, real cap enforcement, nested concurrency and independent qualification of the replacement remain outstanding.
