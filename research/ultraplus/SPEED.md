# Ultra+ speed plan: where multithreading and the GPU can cut UPX time

Status: a plan only. No timed run backs it. The time split below comes from the untimed runs in RESULTS.md (a loaded
host, single thread), so treat each factor as an estimate to measure, not a result.

## Where the time goes now (per input byte, single thread)

| part | cost now | how known |
|---|---:|---|
| byte LSTM, H = 255 (text streams of 1 MiB and more) | ~180-230 µs | reymont 4 MB: 946 s with the LSTM, 123 s without |
| hashed bank: 45 contexts × 8 bits = 360 random table probes, plus 45 run-table probes | ~15-25 µs | memory bound: one cache miss per probe |
| mixer: 9 weight sets × ~320 inputs, dot and update, 8 bits | ~6-10 µs | ~46k float ops per byte |
| model 4 (inside UPX) | ~1 µs | stock ultra speed |
| APMs, match models, coder | < 1 µs | |

On a 256 KiB cut without the LSTM (most binary and structured blocks) this gives ~30-40 µs/byte, which matches the
measured 45-140 s per cut once the load of 40-100 is allowed for. On text over 1 MiB the LSTM is 80-85% of the time.

## Options, by expected factor

The format constraint for all of them: the decoder must reproduce every probability exactly on every ISA (FORMAT.md
§25), and gates that change output bytes may not depend on thread count. So parallel work must keep a fixed order of
float operations, or the contract must name the new order through a new sub-version.

| # | change | where | expected factor | format | notes |
|---|---|---|---:|---|---|
| S1 | **LSTM rows across threads, lockstep per byte.** Each thread computes a fixed slice of the 3·H gate rows and of the 256 output rows; each sum keeps its own order, then one barrier per byte. BPTT every T bytes splits the same way | encode and decode | **3-3.5× on the LSTM with 4 P-cores** (2-2.6× on whole text streams) | none: per-row order is unchanged | barrier cost ~1-2 µs per byte against ~200 µs of work. The best first step |
| S2 | **NEON kernels for the LSTM and the mixer**, keeping the 8-lane tree (mixer) and adding a named lane tree for LSTM rows | both | 2.5-4× on the LSTM, 1.5-2× on the mixer | LSTM rows: new sub-version (the tree is part of the contract). Mixer: none (it already has the 8-lane tree) | stacks with S1: ~8-10× on the LSTM in total. Codex's #63 shows +10-17% from NEON on CM4 alone |
| S3 | **Nibble-bucketed bank** (one 64-byte line per context per nibble, as model 4 does) plus a prefetch at the nibble boundary | both | 2.5-3.5× on the bank (360 to ~90 misses per byte); 1.6-2× on non-LSTM streams | new sub-version (table layout changes the collisions, so the bytes) | the main lever for binary and structured blocks, where the LSTM is off |
| S4 | **Lockstep threads for model groups per bit** (model 4 / bank half A / bank half B / mixer sets) with spin barriers | both | 1.3-1.7× on non-LSTM streams | none | per-bit work (~4 µs) is only a few times the barrier cost. Worth it only after S3 |
| S5 | **Deferred LSTM training:** run BPTT for window k while bytes of window k+1 are coded, so training never stalls prediction | both | up to 1.5× more on text on top of S1 | new sub-version (weights update one window later) | changes the model slightly. Measure ratio first |
| S6 | **Independent blocks in parallel** (already how Kolmo uses -T for blocks) with a block size fixed by the input, never by -T | both | ~N× with N blocks | none | costs ratio: enwik8 as two 50 MB blocks is estimated at +0.5-1%. A cold-storage option, not a default |
| S7 | **GPU (Metal) for the LSTM of several independent streams at once** (blocks, table columns, graph leaves): batch B streams per kernel | encode and decode | ~B× on LSTM throughput when B ≥ 8 streams are live; **no gain for one stream** (batch 1, launch latency ~10-50 µs per step) | needs a GPU-exact arithmetic contract: no FMA, a named reduction tree, IEEE fp32, so CPU and GPU decode the same | high risk: Metal's fp32 contract and fast-math defaults must be pinned. CPU fallback must stay bit-identical |
| S8 | **GPU for encoder-only work:** the sampled gate's trial windows, parameter search, routing probes | encode only | removes the gate's ~5-10% overhead; enables per-stream parameter search at no wall-time cost | none: the decoder never runs it | safe, since output depends only on the chosen parameters, which the stream records |

## Suggested order and the combined estimate

1. S1 (no format change): text streams 2-2.6× faster.
2. S3 with a sub-version bump, re-measured on the dev and holdout cuts, because collisions change bytes: non-LSTM streams 1.6-2×.
3. S2 (LSTM tree named in the contract): text a further ~2.5-4×.
4. S8, to make parameter search free on the encoder.
5. S7 only if the GPU-exact contract holds on Apple and x86 GPUs. Otherwise keep the GPU encoder-only.

With S1 + S2 + S3, the full-enwik8 decode (16,919 s now, H = 255) would drop to roughly 2,000-3,000 s on 4 P-cores.
That is still 20-50× slower than stock ultra, and about 20-30× faster than cmix by LTCB's published speeds. None of
this changes the ratio verdict in RESULTS.md, and each step needs the effect map (bytes per type, encode/decode, RSS)
and a sealed-holdout check before it lands.
