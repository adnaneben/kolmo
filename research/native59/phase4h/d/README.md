# D and D2, causal matches and hierarchical nibble coding

**Reject blanket replacement of H.** On eight generated, exposed inputs
D reduced serial decode decisions from 1,639,160 to 327,743, but lost all
seven coded cases and 7,488 bytes in total. D2 recovered 5,646 bytes at the
cost of four expert normalizations and four posterior divisions per nibble.
It won only on duplicated noise and still lost 1,842 bytes. No clock,
throughput, physical memory, product win or independent validation here.
The lead uses unchanged D in the common study. D2 is a separate local study.

## Evidence and scope

The first [plan](plan.md) predates the observations. [Generated inputs](inputs.py)
use seed 0x4d0e, 237,663 raw bytes, no files from prior panels. The
[27-arm wave](wave.csv) includes every omission, pair and counterexample.
After inspecting that wave, [one further hypothesis](d2-plan.md) fixed D2
before its [eight observations](d2.csv). Both waves are development evidence
on the **same** inputs. Record, padding, width, abrupt and tar share generated
material. The eight rows are not eight independent samples.

| Input | Raw | Forced H | D | D − H | D2 | D2 − H |
|---|---:|---:|---:|---:|---:|---:|
| record | 32,768 | 6,334 | 6,985 | +651 | 7,011 | +677 |
| tar | 20,480 | 5,962 | 6,446 | +484 | 5,966 | +4 |
| copy | 32,663 | 16,943 | 18,009 | +1,066 | 16,785 | −158 |
| padding | 32,768 | 3,023 | 3,194 | +171 | 3,192 | +169 |
| drift | 32,768 | 24,676 | 27,956 | +3,280 | 24,817 | +141 |
| width | 20,680 | 4,769 | 5,364 | +595 | 5,370 | +601 |
| abrupt | 32,768 | 17,627 | 18,868 | +1,241 | 18,035 | +408 |
| noise, raw price | 32,768 | 32,768 | 32,768 | 0 | 32,768 | 0 |
| Total | 237,663 | 112,102 | 119,590 | +7,488 | 113,944 | +1,842 |

These are **primitive** comparisons with exact n externally known. Price
is min(n, actual emitted length), assigning n to a decline. H is forced
M4C1 MIX, outside P4X1 routing. Both compact and sparse match its entire
wire on all cases. H includes a 16-byte header with two CRCs. D and D2
use a four-byte size and need enclosing integrity. On the seven accepts
the comparison already favors D by 84 header bytes. Excluding all internal
headers, but retaining final states, D loses 7,572 and D2 loses 1,926.
Raw discount on noise excludes 16 M4C1 bytes. No charge here for an outer
selector common to raw vs coded, a file container, thread request or route.
There is no mode oracle. The format must be selected independently of the
block in this study. The [control builder](controls.sh) is separate and
produces the actual A, H and safe no-MIX workers for integration.

## What bank ablations falsified

[study.py](study.py) applies the two 4G overlays to scratch, and separately
instruments original MIX and omits banks. An omitted bank has no page,
support, feature, dot, learning or observation effect, with old heap still
reserved. The order-five match predictor remains available. Weight updates
and learner row choice can change, so these are intervention costs. The
fixed subset keeps banks 0, 1, 2 and 4. Its 9,506,020 counted encode dot
products versus MIX's 20,911,704 still leave 1,639,160 accepted decode splits
and cost 4,562 bytes. Compact retained those products, sparse used 14,674,604.
Backoff used no dot products, lost 27,065 bytes and still split each bit.

| Removed bank | Context | Δ bytes | Removed pair | Pair Δ | Interaction |
|---:|---|---:|---|---:|---:|
| 0 | unconditional | +849 | 0,1 | +1,037 | +103 |
| 1 | previous byte | +85 | 1,2 | +476 | +47 |
| 2 | two-byte suffix | +344 | 2,3 | +1,121 | +283 |
| 3 | three-byte suffix | +494 | 3,4 | +604 | +33 |
| 4 | five-byte context | +77 | 4,5 | +139 | +28 |
| 5 | eight-byte context | +34 | | | |
| 6 | folded token | +900 | 6,7 | +2,034 | +80 |
| 7 | six classes | +1,054 | | | |
| 8 | second preceding byte | +43 | 8,9 | +120 | +20 |
| 9 | fourth preceding byte | +57 | | | |

Interaction equals pair Δ minus both singles. Even the weakest single
costs bytes overall, and suffixes two and three lose a further 283 bytes
together. On drift, omitting bank 2 saves 46 bytes while removing bank 0
costs 621. The token and class costs suggest trying a small class-conditioned
literal prior next, screened on record text and adversarial drift. Do not
treat a context's apparent low marginal cost as independence.

## D protocol and bounds

[d.c](d.c) uses an isolated, caller-identified stream. The sole header is
n, unsigned 32-bit little endian. Legal n is 11 through 128 MiB. Only emit
if length z < n. Encoder returns zero on decline or failure. Decoder returns
zero only for a structurally valid stream, with exact expected n, 10 ≤ z < n,
all digits consumed and the canonical final code. No shared state. Use
disjoint buffers and authenticate or checksum in an outer service before
committing data. A structurally valid alternative message is possible.

1. Start with zero history, tables and streak. At position i ≥ 4, hash the
   preceding four bytes as a big-endian word multiplied by 2,654,435,761
   modulo 2³², high 16 bits. If no streak, consider the last position in
   that slot, requiring the exact four-byte suffix. Refresh the slot even
   during a streak. Continue a hit from the preceding candidate plus one.
   Its distance stays positive through overlap. A valid candidate yields
   one KT match flag with counts keyed by previous high nibble and
   min(7, bit length of streak). Masses are twice each count plus one.
   Halve both counts rounding down when one reaches 4,096. A hit outputs
   the predicted byte, extends the streak and skips both literal updates.
   A miss resets the streak. Without a candidate, emit no flag.
2. Encode other bytes high nibble then low. Use context c = 0 on high,
   1 + high value on low. Three histograms are global by c, previous byte
   by c and preceding pair by c. The third uses a tagged direct map with
   the high 14 bits of the same multiplication on 17 × pair + c. Mismatched
   tags predict zero counts. Missing history is zero.
3. For global counts g, start with masses 1 + 2g. For each successive
   histogram h, let a = 1 + number of occupied bins. Replace the vector m
   with a m + sum(m) h. This backs off to the parent when h is empty.
   If the high nibble agrees with a failed prediction, remove that byte
   at the low nibble before normalizing. After deciding both nibbles,
   update high then low, replacing mismatched tags. Before adding one,
   floor-halve every bin at total 192 for global or 96 otherwise.
4. Range width W starts at 2⁴⁸. For cumulative count s, mass b and total T,
   set u = floor(W/T), low += s u and W = b u. Discard the remainder.
   While W < 2⁴⁰, emit a leading low byte and shift both by eight.
   Propagate carries into the big-endian prefix, excluding the header.
   Each carry clears at most one run of FF digits and increments one digit.
   Every cleared FF previously arose from emission or an increment, so
   cumulative carry work is linear. End with six big-endian low bytes.
   Decoder tracks the distance above low, rejecting offsets ≥ T u.
   The [Python reader](ref.py) instead uses an absolute lower endpoint and
   a sliding six-byte code. No hidden seed, table, exception or padding bits.

Maximum D mass sum is 400 × 113² = 5,107,600. At least 15 symbols remain
after excluding a predicted low nibble, and every eligible mass is positive.
The range unit is positive, widths and offset products ≤ 2⁴⁸, and adding
to low stays below 2⁴⁹. All transitions use integer operations. Scratch
is one calloc of 734,524 + min(cap,n−1) bytes on encode and 734,524 + n
on decode on the measured ABI. This staging leaves outputs unchanged on
failure. D's structural table is smaller than the wave's peak H request
of 2,759,682 and compact or sparse request of 2,146,850. This does **not**
bound physical peak or ensure lower memory for small or very large inputs.
Multiply per-call commitments by actual concurrency and add I/O, stack,
allocator and enclosing work. No TLS, SIMD, threads or cancellation API.

## Alternative models and discarded work

* Updating literal counts on hits costs 1,356 B versus D. Freezing literal
  counts for eight input bytes, then replaying queued observations in order,
  costs 39 B and 56 state bytes. Matching remains serial. Four-bit counts
  with halving at 15 save 166,024 state bytes but cost 3,632 wire bytes.
  Removing the match channel loses 19,798 bytes. These are fixed study
  variants without a multiplexed format. Their C readers are paired with
  the same configuration. Only D and D2 have independent Python readers.
* [D2](d2.py) generates dedicated C and Python implementations from the D
  scaffolding in scratch. Each nibble depth has four weights summing to
  1,024, initially equal, on uniform, global, order-one and order-two
  experts. Exclude the failed byte first. For expert total t and weight w,
  multiply each count by floor(2²¹ w/t). For the observed symbol, divide
  1,008 units proportionally among these four contributions by differencing
  floors of cumulative shares. Add four to each weight. Every factor is
  positive since 4 × 2²¹ exceeds 5,107,600. Combined mass ≤ 2³¹, and
  64-bit intermediate products cover updates. This quantized mixture has
  no asserted CTW or universal regret guarantee. D2 gains 3,139 B on drift
  and 1,224 on copy versus D, but spends 26 more on record and six on width.
* On noise, MIX fell back after 261,904 splits. D stopped after 61,093
  decisions, D2 after 65,297. Uncensored shadow encodes cost 35,142 and
  32,894 bytes, both too large. They are diagnostics. The real API rejects
  both. The study's two simultaneous states and oversized shadow buffers
  are additional test costs, outside the single-call service.
* Drift D incurs 223,573.12 ideal prediction bits against 197,254.03 for H.
  D's six final bytes and quantization together cost 42.88 further bits
  on this file. Even removing the entire entropy-coder overhead could
  not repair this predictor. D2 drops its drift loss to 198,439.81 bits.
  Its copy saving is a specialist result only.
* Each D byte has one to three serial intervals. Match and context choices
  depend on prior output. Even with zero-cost entropy coding, a single
  stream has n ordered byte decisions. For D2, 16-way counts, mixed mass
  generation and weight updates add work. A decision count cannot prove a
  speed ratio. If fraction f of time were coder-only, removing it would
  cap speedup at 1/(1−f) with other work unchanged. No measured f here.

## Reproduction and fields

From the repository root on an idle development host, in the one permitted
development slot, stop on any quiet-window failure. The archive verifier
reads reports only. The second command reproduces the wave, D2 and audit
into **new empty scratch**. It is for separately authorized verification,
not a request to repeat this successful matrix.

```sh
g=research/native59/phase4cdef/guard.py
p=research/native59/phase4h/d
python3 -B "$g" python3 -B "$p/verify.py"
python3 -B "$g" sh "$p/replay.sh" "$scratch"
```

[wave.json](wave.json) pins seed, parent, platform, flags and hashes.
[d2.json](d2.json) adds hashes under the same compiler and flags. Binary
digests identify observed builds. Paths and link IDs can differ on replay.
[verify.py](verify.py) checks source, data, decomposition, restored hashes,
decisions and totals and, when replaying, exact CSV and sanitizer log bytes.
Other toolchains may differ at floating-point reporting precision. Preserve
differences separately. Neither probability calculation uses floating point
on the coded path. Trace-only builds sum log losses and check identical
plain H, backoff and D/D2 bytes. Compact and sparse are compared with
plain H. Compare the logical D final state and complete encode/decode
telemetry on every shadow trial, including rejected D attempts.

The CSV wire columns count header, renormalized payload and final state
once. M4 raw rows have no attempted compressed length because of early
termination. D declines have no emitted bytes and hash the full shadow
stream. Trial steps, loss bits, binary Brier mean and ten-bin absolute
calibration error cover attempted events, including the event that runs
out of room in H. D's binary events are only match flags. H's are all
coded bits, so never rank their calibration as the same task. First 256
and last half report pre-update online loss by raw position. H fallback
reports the observed prefix only. The error column includes final digits
but excludes headers. Actual steps are counted on capped calls. Dot and
observe columns count H predictor products and binary count observations
only. The initial H trace test stopped twice on its first row because a
heap-size metadata field was written before comparing traces. Moving the
field after comparison fixed the harness. No codec revision or rerun of
successful rows was involved.

[audit.py](audit.py) compiles six independent ASan/UBSan builds and
[audit.c](audit.c) checks exact and one-short output, input and allocation
bounds, deterministic re-encode, no partial output and mutations. Each
[audit.log](audit.log) pair reports counts and SHA-256 over length-prefixed
original, encoded and restored transcripts. Four delay8 mutations were
canonical different messages and reproduced exactly on re-encode. This
reinforces the need for an outer checksum. No general corruption guarantee,
TSan, portable ISA, physical-machine or qualification result follows.

The D author inspected the project's native 4C mixer, 4F safety planner
and 4G experiments. The study intentionally uses these controls and their
patches. The new C codec uses only standard C headers. No vendor source,
external model tables, private input or legacy codec is linked by d.a.
This is independent development with disclosed exposure, pending separate
provenance review.
