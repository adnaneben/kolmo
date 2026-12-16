# K4I8-PAIR-v1 · paired level-8 STORE-fallback diagnostic · plan

Phase 4I.4 · research only · private development diagnostic · preregistration text

This plan is an equivalent written from the specification embedded in the owner's brief, not a copy of
the original design file.

- Owner brief: `CLAUDE-START-HERE.md`, SHA-256
  `3bf18b56d0b2d1bbd0baf29f6ddfbab4fcc79508affb4ba14a958ac8b2211e3a`. Its sections "Preregistration ·
  K4I8-PAIR-v1", "Observables", "Execution contract", "Fixed call and scratch ceilings" and "Analysis"
  are the binding specification of this plan.
- Original design: `Kolmo-4I4-Design-and-Preregistration.md`, SHA-256
  `d7c3543066599ac9f7bc8e9e36fcc77e0f2ef584232616b5630a9375f6b65ff5`. The working copy named in the brief
  was hashed before use and matched. The design is cited separately. This plan neither includes nor
  replaces it. Where the two disagree on a fixed rule, the stricter reading governs, and any such case is
  listed under "Resolved interpretations" at the end.

Nothing in this directory generates data, calls a codec, loads a Kolmo library or measures time until the
registration, plan and generator hashes are committed and posted on the coordination issue (#57).

## 1. Question, scope and limits

The unchanged level-8 STORE fallback overlay (called S) is tested on synthetic data. The question is whether
exact prefix reuse can account for the old paginated-remap saving, and when temporal dependence between
neighbouring packed 12-bit samples survives as byte structure that actually pays. A null or an early stop
completes the assignment. Automatic adoption stays rejected. The result is a mechanism finding for owner
review only.

Fixed limits. Original synthetic inputs only. No reuse of exposed bytes, earlier seeds, recuts, transfer data,
frozen experiments or holdout information. No measurement of time, speed, latency, physical peaks, power or
scaling. No access to protected resources, schedules or the timing queue. No new fresh panel, no extra
implementation lane, no paid service, install or corpus download. No product, routing, default, wire,
registry, dependency, CI, mirror, packaging or release edit. No promotion, merge, freeze, publication or
independent evaluation. The 4I.5 hardware qualification and Phase 5 stay closed. Git changes are limited to
`research/native59/phase4i8pairs/`.

Journals carry no wall-clock times. Only sequence numbers, keys, sizes, return codes and digests are recorded.

Pins, from the brief:

| Name | Object |
|---|---|
| H0, audited draft #161 `codex/phase4i-native-validation` | `67dffbbe302cc1e40e5935a46e4195150a1736f3` |
| #160 `codex/phase4h-native-research` | `65e0ca3e4dc2e60940df617b201f1fa4629c13d2` |
| M, main and locked stock | `8e2d15029a09eebb9060f473a774c944774304c8` |
| R, 0.0.3 release candidate (V identical) | `ab747ee3a732ebac64b02edee31eacd9cd9f2f2a` |
| M `src` tree | `57a5f5d5dac61f07be8fe4ca1d374130b9afa855` |
| R `src` tree | `8b0c4c922e4860d9b7d840104f9247f7157b1f93` |

## 2. Enrollment

Exactly three paired designs, six raw buffers of 49,152 B each (294,912 B), in this order. No headers, tags,
filenames, extension hints, metadata, padding or transform. One input occupies one row. No family substitutes
for another. Never count a control, another seed, team, variant, pin, or both halves of a pair.

| Order | Row | Family | Seed | Role | Counted | Treatment or control | Prior prediction |
|---:|---|---|---:|---|---|---|---|
| 1 | `P_T` | P `page-reissue` | 12650401 | treatment | yes | reissue distant page prefixes | Raw 18 then STORE on both P rows. If admitted: P_T paid, P_C declines. |
| 2 | `P_C` | P | 12650401 | control | no | disrupt reissues within byte phase | |
| 3 | `H_T` | H `adc-hold` | 12650402 | treatment | yes | episodic sample holds | 18 then STORE on a high-entropy background. T paid if reached, C declines. Stock capture of T is a credible rival. |
| 4 | `H_C` | H | 12650402 | control | no | word reorder with matched byte lanes | |
| 5 | `J_T` | J `adc-jitter` | 12650403 | treatment | no | nonzero noisy increments | Stock coding or another bypass for T. Otherwise a capped decline. |
| 6 | `J_C` | J | 12650403 | control | no | same constrained reorder | STORE, then decline. |

Only `P_T` and `H_T` count. J is a deliberate contrast within packed signals. An unexpected paid J supplies no
vote. P and H are two source mechanisms with separate sources, streams and interventions. They are not
independent evidence across implementations or natural populations.

## 3. Canonical streams, draw and shuffle

Within each family, for each exact ASCII label L, one stream starts at counter 0. Block c is the 32 raw bytes of
SHA-256 over

    ASCII("kolmo/K4I8-PAIR-v1/") || LE32(family_seed) || ASCII("/") || ASCII(L) || 0x00 || LE32(c)

Decimal label indices have no leading zeroes. No newline. Bytes are unsigned and offsets are zero-based. An
ellipsis includes both endpoints. Only `[start,end)` excludes the upper endpoint. Blocks are concatenated in
ascending order, and each label reads continuously from its own cursor.

- `word()` consumes two bytes as LE16 and masks with 4095.
- `draw(m)` consumes successive LE32 values `u` until `u < floor(2^32/m)*m`, and returns `u mod m`. Each draw is
  limited to 32 tries. A draw that exhausts them invalidates the study.
- `shuffle` is the in-place Fisher-Yates pass for `i` from `len-1` down through 1, swapping `i` and `draw(i+1)`.
  Empty and singleton arrays use no draws.
- Each distinct label starts once. The two shuffled controls take their words from the designated treatment,
  never from a second source.
- Labels, per family: P `template`, `tail`, `order`, `break/k/r`. H `base`, `where`, `even-order`, `odd/l`.
  J `initial`, `step`, `even-order`, `odd/l`. Placeholders are replaced by their decimal values.

## 4. Constructions

**Packing.** For 12-bit a, b take the three little-endian bytes of `a | (b << 12)`. With `A = a & 255`,
`B = (a >> 8) | ((b & 15) << 4)`, `C = b >> 4`. Inversion: `a = A | ((B & 15) << 8)`, `b = (B >> 4) | (C << 4)`.
Example: a = 0xABC, b = 0x123 gives bytes BC 3A 12.

**P (`page-reissue`).** Read consecutive 192-byte templates `U[0..31]` from `template`, 64 consecutive 576-byte
fresh tails `V[0..63]` from `tail`, and shuffle `[0..31]` with `order` to obtain `pi`. The first 32 pages in both
rows are `U[i] || V[i]`. For `k = 0..31` the next page `i = 32+k` in `P_T` is `U[pi[k]] || V[i]`. In `P_C` start
with a copy of the same `U[pi[k]]`. For `r = 0..3` independently shuffle its 48 entries at offsets `r+4j` using
`break/k/r` with k and r replaced by their decimal values, scatter back to the same offsets, and append `V[i]`
unchanged. Pages are concatenated in increasing `i`. Each intentional distance is `768*(32+k-pi[k])`, between 768
and 48,384 B. Invariants: the unchanged first half, every tail, each per-page prefix histogram and each
prefix's histogram within phase mod 4 agree exactly between the rows. Templates are distinct and tails are
distinct. The intended `P_T` mapping holds. No second-half `P_C` prefix equals a complete first-half template.
The `P_C` permutation deliberately destroys order and also changes local contexts.

**H (`adc-hold`).** Draw 32,768 consecutive words with `base`. In epoch `e = 0..31` set
`s_e = 1024e + 128 + draw(640)` with exactly one draw from `where` per epoch. Replace the words at indices
`s_e .. s_e+127` by the original word at `s_e`. All other words are unchanged. This is `H_T` before packing. Mark
the fully interior byte interval `[a_e, b_e)` with `a_e = ceil(3 s_e / 2)` and `b_e = floor(3 (s_e+128) / 2)`.
`H_T` must satisfy `byte[t] = byte[t-3]` on every `[a_e+3, b_e)`. The two possible boundary nibbles are never
counted as whole bytes. Each target run is 188 or 189 bytes, so the target total is 6,016..6,048.

**J (`adc-jitter`).** Take one word from `initial`. For `t = 1..32767` take `v = draw(16)` from `step`, and set
`delta = v-8` for `v < 8`, otherwise `v-7`. Then `x[t] = (x[t-1] + delta) & 4095`. This is `J_T` before packing.
Every signed modular step is in {-8..-1, 1..8}. No holds are inserted.

**H_C and J_C.** Separately for each treatment, split the unpacked sequence into ordered whole-word pairs
`(a_i, b_i)`. Form the index permutation sigma by shuffling `[0..16383]` with `even-order`. For each `l = 0..15`
make a queue of whole `b` words with `b_i & 15 = l`, initially in increasing original `i`, and shuffle that
queue with `odd/l`. For each `i` in sigma order output `a_i` and take the next word from queue `(b_i & 15)`.
Every queue is exhausted exactly. Only then pack both treatments with the three-byte rule. The permutations'
hashes are recorded as concatenated LE32 original word indices in new word order (see "Resolved
interpretations"). No post-pack rearrangement.

This preserves the even and odd word multisets separately, the whole 4,096-bin word histogram and all three
256-bin packed histograms exactly. The low nibble of the replacement `b` stays fixed for each assigned `a`, so A
and B travel together. C is redistributed within that nibble stratum. Pack and unpack round trips are verified.
The restricted shuffle leaves some within-pair associations and changes other local contexts. The contrast is
interpreted only for this reordering.

All six SHA-256 values must be distinct. A failed invariant is an invalid design realization. It is retained and
reported, the run stops, and a replacement is never drawn.

## 5. Observables and tests fixed before exposure

1. **Descriptors.** All pair checks, byte and lane counts, page-distance and hold-start parity distributions,
   template mapping, hold locations and ordered stream consumption counts. Empirical entropy
   `H0 = -sum p log2 p` from observed relative frequencies, ignoring zero bins. For H and J: word H0, signed
   modular delta histogram and H0 (deltas mapped to [-2048, 2047]), fraction of zero steps, per-lane adjacent-pair
   equality of A, B and C, adjacent equal triplets and the longest run of equal triplets. For every row: the
   8-by-256 table of previous-byte-high-three-bit by current-byte transition counts over all adjacent packed
   bytes and the empirical conditional entropy. These are descriptors, never estimates of compressed size.
2. **Availability counts.** For P, the exact same-offset common-prefix length with the mapped original, capped at
   192, per page and summed. For H, the count of equal lag-three bytes over the marked target positions only,
   at identical coordinates in its control, and the longest contiguous run per interval. For every row, the
   number of starts whose 3-, 4-, 16- or 96-byte substring occurs at an earlier start (exact equality, overlap
   allowed, once per start), one length at a time with a bounded set. These are availability counts, never
   token counts, and they never screen admission.
3. **Manipulation thresholds.** `P_T` exposes exactly 6,144 mapped bytes versus very few in `P_C`. `H_T` exposes
   6,016..6,048 target bytes versus about 1/256 of positions in the strongly mixed control. A successful
   manipulation needs the control count below 10% of the treatment count. A failed contrast leaves the causal
   question unresolved and does not change the run list. `J_T` should show more C repeats and lower delta
   entropy than `J_C`. If either direction fails, the jitter contrast fails. If `J_T` is selected, that
   falsifies its conditional decline forecast, and the fraction of decoded `J_T` bytes covered by copies of
   length 16 or more is reported. Below 2% is the predefined low-long-match case, which triggers examination of
   short copies and literal costs in the one emitted parse.
4. **Forecast.** On `P_T` or `H_T`, conditional on raw eligibility: selection, and a larger saving than the
   corresponding control. The P sensitivity calculation (80-100% of mapped bytes in 32 tokens at 26-40 bits each,
   6 B fixed, 0-0.2 extra bits per raw byte elsewhere, roughly 3.52-6.03 kB net) is illustrative only. It is not
   a confidence interval or a gate. H has nearly the same gross coverage with a cheap short distance. No
   unconditional byte interval is claimed. A coded stock result, bypass, zero return, equal control effect,
   wrong copy distances, another cause or an inversion can each defeat a prediction, and the report names which.
5. **Three separate conclusions.** Reach is determined by stage A. Payment comes from complete S bytes.
   Mechanism requires matched calls plus the copy evidence of section 11. A stock win on the treatment can
   support a useful ordinary coding result while censoring the fallback comparison. An uncalled S outcome is
   never inferred from the control or another preset.

## 6. Checkpoint 0 and execution contract

1. Claim on #57 only, check AGENTS.md and acceptance rules, preserve other owners' work. One lead, one research
   branch, one draft, one registration. Commit the reviewed plan and generator first, then the adapter, checks,
   analysis and offline verifier.
2. Code: `recipes.py`, `run.py`, `audit.py`, `tokens.py`, `verify.py`, `lock.py`. Old runners are never executed
   and old panel builders never imported. Interfaces and schemas are reused from E0
   (`phase4i8eligibility`) and S0 (`phase4i8store`). The minimal ctypes declarations follow `phase4i/lab.py`,
   with the GPU disabled on each library load. `i4_direct` is never called. Locked libraries stay intact.
3. Commit this plan, canonical `REGISTRATION.json`, the code, `BUILD.json` and the verification procedure. The
   registration holds parent and source commits, pin and tree IDs, the SHA-256 of this plan and of all
   generator, harness, analysis and inherited assets, compiler and flags, library IDs, settings, the six rows
   with roles and labels, predictions, thresholds, budgets, guard and cutoff rules. Serialization is UTF-8, LF,
   sorted keys, separators `,` and `:`. The hashes of the registration and of its containing commit stay outside
   the file. Commit, registration hash, plan hash, generator hash, exact scope and caps are posted on #57 and
   verified, with the remote tip, before any data.
4. Generate the six rows once in a new private scratch directory. Check invariants, measure descriptors, commit
   the input manifest and checksums with no bytes in Git. Raw inputs and wire frames stay in scratch.
   Journals record an attempt before each native call and the result immediately after, append-only, flushed
   and fsynced. The unique key is registration digest, stage, row, arm, level, requested team, explicit memory,
   and subcheck or reader. No retry. After an interruption only provably unattempted cells resume, under
   identical code, registration, inputs and verified guard. An unmatched start, lost bytes, invalid digest,
   inconsistent journal or unexplained gap is inconclusive. It is never a reason to regenerate or replay.
5. Every experimental command runs through `phase4i8store/guarded.py`: the exclusive nonblocking development
   slot, background QoS, and `phase4cdef/guard.py` with its quiet-window check. Commands are serialized. An
   occupied, unavailable, ambiguous or interrupted guard stops host work, and started attempts are preserved. The
   guard, its slot and the protected queue are never created, cleared, bypassed or inspected.

## 7. Stage A · stock only

For each row in enrollment order call M-clean at 7, 8, 9, then R-clean at 7, 8, 9, then A-stock at 8, all with
team T1. On `P_T` only, after its ordinary cells, call M-clean, R-clean and A-stock once each at level 8, T1,
with memory `1 GiB - 1` (1,073,741,823). Require error -12, no frame, and the A job and blocks unreached. No S
library is loaded at this stage. Ordinary settings for both stages are the CPU one-shot buffer
`i4_encode(source, n, out, 2*n+4096, level, team, 1073741824, 0, 0)` with no rebuild or policy override. The
output capacity is 102,400 B for these rows.

For every positive result: guards around buffers, full length, `i4_size`, `i4_decl` within the cap, CZN1 magic and
version, block count, raw and coded lengths, offsets, plan bytes, flags, metadata and actual wire IDs;
reconcile `32 + 16*blocks + sum(indexed compressed bytes)` including plans; record frame SHA-256 and byte count.
Both stock readers (M-clean and R-clean) at T1 must return exactly n bytes identical to the input for every
ordinary frame. A-stock is compared with M8 byte for byte. R's independent wire layout and size are recorded. A
observes M only.

Immediately after A, extract `l8_eligibility_count/key/value` with the exact key sets of E0/probe.h and
E0/audit.py: 6 wrapper, 11 job and 20 block predicates (37 in all) per reached outer block, plus the 17 facts.
Log every observed failure, stage counts, original plan, raw-pointer equality, lengths, prior and final body,
reservation, allowance and declared and required limits. Unreached stages and hidden internals are explicit
"unavailable" entries. Missing evidence never passes. A demonstrated early stock exit is distinguished from a
broken observer. Complete records are required on reached stages. Resource checks behind vetoes are
hypothetical only.

**Admission, by A and M only.** All 37 predicates true; one outer plain `MK_DATA` segment and block; ordinary
buffer preset 8; `4096 <= n < 65536`; initial R_LZMA level 1; columns and rebuild off; an actual full raw BWT
codec-18 call and a final raw BWT 18 with final `cl = 0` or `cl >= n`; no metadata or transform; `T_NONE` or an
unapplied `T_WORD`; no MP3, image or audio veto; and an actual M wire STORE (codec 0, flag 0, raw bytes, zero
plan, length `n+52`). All resource tests are checked. A STORE codec ID alone never qualifies. Every enrolled row
reports its stock capture, partial trace, bypass or blocker.

**Resource arithmetic.** `m = (n+101)//50`; allowance `= min(slot, n-m) >= 16`; the work estimate
`12*pow2(n) + 4 MiB` is at most both 5 MiB and the existing reservation; the decode need
`2n + slack + 1 MiB + pow2(n+slack) + 2 MiB` is at most the explicit nonzero decode cap, with
`slack = floor(n/8) + 16384` and `pow2` rounding up from 4,096. At n = 49,152 the predictions are: work
4,980,736 B, decode need 3,397,632 B, m = 985, body ceiling 48,167 B if the slot permits, STORE 49,204 B and
selected frame at most 48,219 B. The rounded frame declaration is separate. A mismatch between these
arithmetic predictions and the observed facts is a failed essential check. Only attempts and bytes offered to
the coders are counted, never time or physical footprint.

**Payment and level-order interval, before B.** For each eligible row, with `a_p = max(0, B_p8 - B_p7)` and
`b_p = max(0, B_p9 - B_p8)`:

    lower = max over p of (M9 - b_p)
    upper = min(52 + min(slot, n-m), min over p of (M7 + a_p), min over p of floor(98 * B_p8 / 100))

An empty interval means payment and level order cannot both hold for that row. It is reported without changing
admission. (Check on the brief's historical remap: triples (49,722, 57,396, 50,322) give [50,322, 56,248].)

**The gate is committed even on a stop.** The exact schedule is joined to the receipts independently. The stock
attempts, receipts, observations, input manifest, blocker list and `ADMISSION.json` are hashed and committed.
`ADMISSION.json` binds the registration, code, build identities, input hashes, all stage-A evidence, eligible
keys in original order, qualifying primary families, authorized call count and decision. Its commit and SHA-256
are posted and verified on #57 before any S load or invocation. The gate stops with zero S calls if `P_T` or
`H_T` is ineligible, parity fails, or an essential check is missing or invalid. A valid stock bypass is an
activation failure. A harness or identity failure is blocked or inconclusive. No row is replaced. Controls and J
never open the gate.

## 8. Stage B · only if both P_T and H_T qualify

The driver requires the committed permit digest from the verified #57 entry, supplied explicitly. It rehashes all
bindings and rederives the entire admission list from A independently before loading S. Only on admitted rows
(every row eligible by A, including admitted controls and J arms) it runs S-clean at level 8 with teams T1, 4,
10, followed by S-trace at level 8 with teams T1, 4, 10. No forced calls or levels outside this list. The
fallback is never run on an ineligible partner to complete a pair.

- Each call captures all seven `l8_store_stat` fields: attempted, raw, bwt_size, allowance, coded, memory,
  selected. Required: attempted = 1, raw = n, bwt_size = A.final_body, allowance = A.allowance, memory =
  A.estimate. S-trace dispatch events and observed block owners are retained when available. Requested teams
  and observed workers are distinguished. Stats and full frames must be byte-identical across clean and trace
  and across all teams per row. Guards, size, layout and declaration are checked as in A. Every emitted frame
  must restore exactly through M-clean, R-clean and S-clean at the requested team.
- A selection requires `0 < coded <= allowance`, codec 24, one flag-zero block, zero plan, indexed length
  `4+coded`, full frame `52+coded`, and the actual M margin. A decline records the zero result and requires the
  exact original M8 STORE bytes including header, checksum, index and plan. A censored unbounded result is
  never estimated. Any contradiction is a defect.
- For every selected S-clean team's frame, E0's four negative checks run at decoder T1 on all three readers, one
  change per call: remove the final byte; shorten output capacity to n-1; flip bit 0 at frame byte 40; set the
  decoder memory cap to `i4_decl - 1` without editing the declaration. Otherwise n and the declared memory are
  used. A negative status is required, each code is recorded, and adapter refusals (return -102) are
  distinguished from library refusals. A guard, integrity, bounds, reader or determinism failure halts further
  native work and disqualifies a positive decision. Completed evidence is retained and remaining cells are
  marked unrun. Ordinary declines, stock wins or adverse sizes remain observations and prompt no selective
  stopping.
- Only results and receipts go to Git. Inputs and frames stay in locked scratch. No binaries, raw corpora,
  archives, credentials or machine-private data enter the draft.

## 9. Ceilings

Let e be the number of admitted rows actually authorized (0 on an A stop, otherwise 2..6) and w the number of
selected rows among them. Every attempted call counts, including a failed one.

| Work | Planned | Maximum |
|---|---:|---:|
| A ordinary encodes plus floor refusals | 6x7 + 3 | 45 |
| B encodes | 6e | 36 |
| Positive readbacks | 42x2 + 6e x 3 | 192 |
| Negative readbacks | 3 teams x 3 readers x 4 checks x w | 216 |
| Independent selected-body inspections | w | 6 |

At most 81 encode entries, 408 decoder entries and 6 independent token reads, 495 combined. A normal A stop is
45 + 84 = 129. Frame-size and declaration queries are counted separately, one of each per ordinary positive frame
(at most 78 of each). They are metadata reads. Internal work in one library call is not another cell. The GPU is
disabled on each library load. No smoke encodes, alternate measurements or budget recycling. All new scratch
(recovery exports, objects, binaries, inputs, retained wire bytes, journals, analysis files) is limited to
1,073,741,824 B on disk under one private root. Tracked evidence is capped at 16 MiB, so receipts are compact
and the full token details stay in scratch. Capacity is checked before every step, and the run stops before any
ceiling. At most two stock library build stages, one S0 build and one E0 build if needed. One generation pass.
No unguarded computation, timing or holdout activity.

## 10. Identity and guard

Library paths come from `BUILD.json`. Each library is an exact, regular, non-symlink file whose SHA-256 is
rehashed immediately before load, and the loaded arm's digest is logged with each receipt. A mismatch, missing
source, irreproducible hash or unavailable guard blocks exposure: the failed receipt is kept, the study closes
as blocked and is reported to the owner. There is no current build, relock, alternative binary or weaker
identity check. Compiler on record: Apple clang 21.0.0 (clang-2100.4.1.1), arm64-apple-darwin27.2.0,
`-O3 -mcpu=native -ffp-contract=off`. CPU only, GPU disabled, assertions on, bytecode writes off.

## 11. Reading the paid parse

One read-only, independent pure-Python token inspection reads each selected S-clean T1 body (offset 52 of the
frame) from scratch, written from M `src/algo/klzma.c` lines 823-903 and the state functions. It checks the
single-block layout, property 93 (lc/lp/pb = 3/0/2), range initialization, matched literals, length trees,
new and repeated distances including the short rep, overlap, bounds and exact reconstruction. No native
decoder or encoder is invoked, and nothing is inferred from S-trace alone. Per token: kind, start, length,
actual distance, normalization count `k_i` (range normalization bytes consumed after the five initialization
bytes) and range before and after.

Accounting checks: `z = 6 + sum k_i`, `sum L_i = n`, and exact end of input. The aggregate identity is
`n - z = sum (L_i - k_i) - 6`. The real-valued range cost is `q_i = 8 k_i + log2(range_before/range_after)`,
and `q_i/8 < k_i + 1`. Renormalization does not assign unique physical bytes to a token.

**Marks.** On P, destination bytes in the 32 reissued prefixes whose decoded copy source is the corresponding
position in the original mapped page. On H, bytes in the predefined lag-three targets copied at distance
exactly 3. The same masks apply to the controls. Normal and repeat copies, including the short rep, count, with
overlapping distance interpreted sequentially. No literal counts. `u_i` is the number of marked bytes in token
i. Recorded: covered bytes, target total, distance, length and type counts, and
`credit = sum over u_i > 0 of (u_i - k_i - 1)` bytes. The entire token is charged even when it extends beyond
the mask, and negative contributions are included. Other copy and literal totals are reported too. A decline has
no parse and no credit measurement.

**Material witness (predeclared).** Coverage at least 50% of the designed treatment target and credit at least
985 B. Failure weakens the specified dominant explanation, while other useful matches may exist. This is a
conservative within-stream comparison to raw bytes for those spans. It cannot price the adaptive model that
would follow a different parse, and no alternative encode is made. For J, actual copy coverage and distances
(particularly distance 3) are reported with no vote. A failed or unavailable inspection precludes a positive
mechanism report, while a valid size result is preserved separately. Receipts carry token class totals,
`sum k`, marked `u`, marked `k` and the number of marked tokens, so credit can be recomputed.

## 12. Scoring against each pin

One complete S-clean T1 frame per admitted row. `B_p,l` is the measured complete stock size for `p` in {M, R}
and level `l` in {7, 8, 9}. `Z` is the candidate length. Record `delta_p = Z - B_p,8`, saving `g_p = -delta_p`,
the percentage `100 g_p / B_p,8`, and wins, ties and losses. Comparators are never pooled. A decline uses exact
M8 and can still lose to R. An ineligible row is untested by S and appears with its stock results and reason
only, never with a synthetic tie.

1. **Payment.** P's family score is `P_T` alone and H's is `H_T` alone. Both must actually select codec 24 and each
   must satisfy `100 Z <= 98 B_p,8` against both pins independently. The sum of `g_p` over all admitted rows,
   controls and J included, must be strictly positive against each pin. Tested growth (any `delta_p > 0` on an
   admitted row) must be zero. All safety and parity checks must pass. Reported: `1 - sum Z / sum B_p,8`, totals,
   separate primaries and controls, worst byte and percentage change with row IDs, each gate, and
   leave-one-family-out sums and ratios that drop both members of a family wherever admitted. Empty totals are
   unavailable. The 10% ambition is reported separately. No confidence or population claim is made.
2. **Level order.** For a triple (x, y, z) let `I = (max(0, y-x), max(0, z-y))`. Compare the stock
   `(B_p7, B_p8, B_p9)` with `(M7, Z, M9)` for each p, as in E0/audit.py. S is M-based and changes level 8 only.
   The neighbours are reused stock observations, never extra S calls. The isolated substitution
   `(B_p7, Z, B_p9)` is also reported. The inherited veto on either component increasing against either stock
   triple in the M-based comparison is preserved. A pin-local discrepancy is flagged separately, and a clean
   recommendation is withheld if results conflict. A candidate beating an already tied M8/M9 can create an 8 to 9
   inversion, and every such example is recorded. An admitted trial is never suppressed because this looks likely.
3. **Causal readout.** For each fully admitted pair: `g_p(T) - g_p(C)`, the stock size and route contrast,
   `Z(C) - Z(T)`, match opportunity and actual token evidence. A positive diagnostic for owner review requires
   the inherited payment and safety screen, both primary pairs observed, both P and H control counts below 10% of
   their treatment counts, strictly positive paired effects against both pins, and both material treatment
   witnesses. A paid control is reported as a failed decline prediction, with its credit and alternative
   explanations examined. An unexpected J win is not hidden. J's directional predictions have their own verdict
   and cannot change P or H attribution, and J stays subject to the safety and size vetoes. If a pair is censored,
   the precise gate is recorded and the missing effect is left unknown. Matched synthetic order alone gives no
   mediation and no historical parser proof.

## 13. Decision and stopping rules

Decide once. A valid activation shortfall ends at A. A valid payment, growth, inversion or correctness failure
rejects the unchanged route, with evidence. Missing identity, an invalid realization, an ambiguous attempt or a
broken harness is blocked or inconclusive. A size pass with weak, contrary or censored mechanism evidence is a
size pass only. A fully positive diagnostic goes to the owner for a separate decision. There is no automatic
adoption and no permission to start 4I.5 in any outcome. All failures, counterexamples, residual uncertainties
and unrun cells are retained. No retry, tuning, widened gate, row swap, weight change or further panel.

Stop before exposure on: an unresolved identity or authority question, a moved or competing claim, a guard that
is occupied, unavailable, ambiguous or interrupted, a ceiling that would be crossed, an unmatched attempt, or a
failed invariant. A scientific change needs a new owner decision before exposure.

## 14. Closeout

A final README decision and `SHA256SUMS` (excluding itself) are committed with: plan, lock, build and manifest
IDs, generator and executable harness, attempts and per-cell JSONL, input and invariant receipts, predicate
facts, allowlist and counted roles, refusal details, events and work ledger, reader and negative results, token
summaries and raw-detail digests, pair contrasts, per-pin effects, sensitivity and all omissions. Every frame
and read carries an ID, byte count, exact comparisons, return code and digest. `verify.py` works from committed
receipts alone, without loading libraries or generating inputs. It rejects duplicates, wrong keys, missing
cells without explanations, unexpected invocations and changed digests, checks that all prior manifests are
unchanged, and recomputes decisions including a stop. Receipts cannot independently reproduce scratch bytes
that are absent.

## 15. Resolved interpretations

These readings were fixed before any data and cost nothing in scope.

1. Permutation hashes: SHA-256 of the concatenated LE32 original word indices in new word order. The even word
   from pair i has original index `2i`, and the odd word taken from pair j has original index `2j+1`. The sigma
   index list (pair order) is hashed separately as well.
2. P exposure for the 10% manipulation rule is the sum of per-page common-prefix lengths, the observable named
   in item 2 of section 5. The positionwise equal-byte count is recorded as an extra descriptor.
3. H exposure is the count of equal lag-three bytes over `[a_e+3, b_e)` in the row, at the same coordinates in
   the control.
4. "Parity" in the gate means: A-stock byte-identical to M8, both stock readers exact on every ordinary frame,
   and complete records on reached stages. Any blocker on any row closes the gate with zero S calls. This is the
   stricter reading.
5. Admitted rows are exactly the rows eligible by A. e is their number, and B authorizes 6e encodes.
6. Tested growth is `delta_p > 0` on any admitted row against either pin, as in E0. A decline that leaves M8
   against a smaller R8 therefore counts as growth against R.
7. "C repeats" is the fraction of adjacent triplet pairs whose C lane bytes are equal.
8. Mismatch between the arithmetic predictions of section 7 and the observed facts is a failed essential check.
9. Journals carry no timestamps, so no time measurement exists anywhere in the evidence.
10. Decision classes: `activation_shortfall` (valid stock bypass, ineligible P_T or H_T, no blocker),
    `blocked_or_inconclusive` (identity, realization, attempt, guard, ledger or harness failure), `rejected`
    (payment, growth, inversion or candidate correctness failure), `size_pass_only`, and
    `positive_diagnostic_for_owner_review`. A candidate correctness failure means S frames that do not restore,
    negatives that are accepted, stats that contradict the observer, or clean/trace and team parity failures.
