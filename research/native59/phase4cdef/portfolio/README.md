# Opt-in P4X1 two-encoder size trial

The [portfolio](portfolio.c) runs policy 4 and M4C1 in sequence and emits
the shorter complete P4X1 frame. An equal length selects policy 4. Both
attempts must succeed. A failed reservation, allocation or compression
returns zero. No comparator, filename, stored result or trained routing rule
is available to the encoder. Standard `x4_bound`, `x4_decode_heap` and
`x4_unpack` apply to its output. There is no new wire identifier.

## Admission and cost

For preferred capacity R, query both arms at R. Reserve two complete
R-byte output slices plus the larger scratch estimate before calling
either encoder. This keeps successful bytes independent of the caller's
capacity. The caller output is touched only after both lengths are known
and the winner fits. `x4_portfolio_encode_heap` returns SIZE_MAX for an
invalid or overflowing query. The estimate excludes caller input and
output, stack, allocator metadata and thread runtime. Each inner call
may use the remaining scratch. The trial can pay for two full encodes and
two extra buffers even when both attempts store raw.

## Recorded development cases

The [18 cases](evidence/panel.csv) use fresh T1 frames from the **full**
exchange build. After encoding, [replay.py](replay.py) checked lengths,
stored arms and SHA-256 against the smaller of the previously recorded A
(policy 4) and B (model) frames. Every restored byte matched the input
and all restore hashes matched. Each total includes the 20-byte exchange
envelope, including raw fallback. No external raw cap is applied.

| Panel | A bytes | B bytes | Portfolio bytes | A / B selections | Largest encode reservation |
|---|---:|---:|---:|---:|---:|
| Synthetic | 1,932,449 | 2,044,056 | 1,927,690 | 7 / 1 | 50,047,482 |
| Repository | 1,396,250 | 1,247,024 | 1,247,024 | 0 / 9 | 48,421,110 |
| Source archive | 771,343 | 701,828 | 701,828 | 0 / 1 | 59,799,521 |

No portfolio frame exceeded either arm. The worst change relative to A
was zero on seven synthetic cases. Relative to B the worst change was
zero on all repository files, the archive, synthetic text and random.
Both raw attempts on random produced the same frame. A separate test
distinguishes equal-length frames with different contents. No result
establishes a win against every other P4B1 policy or codec 18.

Every real run checked admission at the exact encode budget and refusal
one byte below, plus the equivalent positive decode budget check. The
[six small cases](evidence/small.csv) additionally checked exact and
one-byte-short output capacity, with no writes on failure. A separately
linked [test double](failure_test.c) checked all three length orderings,
failure of either inner call or either query, and tight capacities and
budgets in [45 combinations](evidence/failure.log). No live allocation
fault injection, sanitizer run, cross-thread or independent hardware
checks were performed on this wrapper. No timings or physical memory
measurements were taken. Keep this as a size-only research experiment.

## Replay

Use an integrated tree with the [exchange](../exchange.h), its existing
`build/peer` objects, the 18 numbered inputs under `build/p4x/inputs`
and the corresponding `panel.csv` and `frames.csv` under `build/p4x`.
From this folder run `sh run.sh` or supply the integration root as the
first argument. The script creates a unique local trial directory. It
reads the original inputs without changing them, checks their contents
again after each run and writes fresh frames. The full object and common
objects are [pinned](evidence/objects.sha256). The worker object and
alternative frame implementations are excluded. The [binary hashes](evidence/binaries.sha256)
identify this local run. The guarded low-priority command encountered a
denied nice adjustment. Both C test drivers required Darwin background
QoS and verified the setting. The quiet-window guard remained active.
