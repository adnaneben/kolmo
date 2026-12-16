# Internal adversarial checks

This is a development-team review of generated probes and recorded calls. No protected resources, timings, prior transfer or independently sealed data. [Eligibility and budget](plan.json). The [owner rules](../../../../docs/ACCEPTANCE.md) and [public compatibility obligations](../../../../COMPATIBILITY.md) still apply.

## TC body controls

[Probe driver](probe.c) · [sanitizer recipe](probe.sh) · [toolchain, object and input hashes](build.json) · [208 direct calls](tc.jsonl) · [64 additional body digests](vectors.jsonl) · [independent arithmetic codec](inverse.py) · [offline check](verify.py)

Eight directed lengths × two modes × thirteen calls = 208. The additional 64 are previous calls from the **new B lane** checked by digest, not additional C jobs. Neither panel is a sample of user workloads. The extreme shifted cycles test lengths on both sides of 32,768 and the 65,535 limit. Perturbed observations at 1,025 and 4,093 bytes exercise restarts. The 87 dirty refusals are observable bytes different from the initial 0xa7 pattern. This method misses writes of the pattern itself.

| Observation | Count or outcome |
|---|---:|
| Initial, exact and same-cap retry writers agreeing with Python | 48 / 48 |
| C inverses and Python restoration on valid frames | 16 / 16 |
| Writer one byte short | 16 refusals, all changed bytes |
| One denied allocation in each direction | 32 refusals with unchanged destination |
| Appended byte, end bit flip and truncated body | 48 refusals, 46 changed bytes |
| Unsupported tag | 16 refusals |
| First coded bit flipped | 14 refusals with changed bytes, 2 legal aliases |
| Declared output n − 1 | 13 refusals, 11 changed bytes and 3 legal aliases |

The five aliases disprove any claim of intrinsic corruption detection. For n=1, either tag is followed by a byte and four zero bytes. The eight fresh equiprobable branches select octet-sized top intervals, so toggling 0x80 changes the reconstructed value while preserving canonical interval termination. Mode 0 for n=4,093, 32,780 and 65,541 also accepts a supplied output length one shorter. An encoder ending with a sequence of zero-valued decisions (the low child) can leave the same final low endpoint even after visiting further edges. When no extra byte leaves the interval, two externally specified lengths can accept the same wire. The extra bits still cost probability mass. A trusted, bounded original length, protected metadata and end-to-end checksum must enclose this representation. Stage output until integrity and exact reconstruction are confirmed. Caller buffers are unusable after a failed call.

The inverse stores only visited model keys in a Python dictionary. Its interval is half-open, with integer end initially 2³². Dropping the common leading byte of both extremal codes translates the retained subinterval to zero-based page coordinates before multiplying both bounds by 256. The forward fixture path supplies source decisions to the same state walker. The implementation used the [B wire specification](../b/WIRE.md) and messages from its author. No TC C function was translated. The reader and fixture writer share Python state transitions, and the additional vectors use the B generators. This separates C logic from the cross-check but does not establish clean-room provenance or independent qualification.

Apple ARM64, clang 21 with ASan and UBSan, O1. No reported sanitizer diagnostics, altered source, canary damage or tracked unfreed model in these calls. Only TC object calloc/free references are intercepted. The direct 789,664 B request equals four bytes times (65,536 + 512 + 131,072 + 8 + 32 + 256). No estimate of stacks, process memory or concurrency follows. A failed writer returns zero like a size rejection. This requires explicit handling of admission failure before any deterministic fallback. The alias and prefix risks are **F for unsupported standalone use**. Entire-product safety is unqualified. No public registry changes.

From the repository root under the guard run `python3 -B research/native59/phase4i4bc/f/verify.py`. It regenerates the directed Python reference streams, checks all committed C receipts, regenerates the 64 B vector hashes using the panel and tiny source generators, and does no fresh-panel evaluation or C measurement. The original B scratch bytes are absent. Reproduction of just the F sanitizer calls, only when authorized, uses `sh research/native59/phase4i4bc/f/probe.sh NEW_ABSOLUTE_TRIAL` followed by `python3 -B research/native59/phase4i4bc/f/verify.py NEW_ABSOLUTE_TRIAL B_VECTOR_PATH EMPTY_LEDGER_DIRECTORY` under the same guard. Reuse the original B vector scratch file when available. Do not redo B matrices just to manufacture it. Independent tools and command lines can change object hashes.

## Image check

[Independent join](image_check.py) reads the [316 A rows](../a/rows.jsonl) with a separate key expansion. It checks scalar equality at the forced endpoint, private graph identity between automatic and forced calls, raw and restored hashes, admission refusals and frame equality across requested teams. Run `python3 -B research/native59/phase4i4bc/f/image_check.py` under the guard. The review assumes the recorded interventions and hashes, with no new image encodes.

Against the 590,313 B M aggregate at -8, A1 costs 3,842 B more despite improving on the legal Z14 replacement by 19,950 B. A2 costs 23,792 B more than M. Each adds three -8 inversions and one U inversion. Even choosing the shortest complete automatic result per file over M, Z14, A1 and A2 could save just 909 B at -8 (0.154% of M), all from one RGB speckle image. The -9 and U hindsight gains are zero. That upper bound describes only this measured menu. Neither arm qualifies for a general claim. Such an oracle could not be used in a bounded product.

## Primary cross-check

[Independent join](primary.py) expands the committed recipe list and matrix into 120 matched slots per family. The join has no code path to generate primary raw files, call the compressor or change an arm. It checks every recipe field, digest equality, declared and requested limits, team consistency, recorded clean/diagnostic parity, supported outer codec/flag labels, KPD2 applicability and exact equality of all N bypasses with M. Twelve mutations include duplicate fields, duplicate or omitted rows, unknown arm, broken restoration, unsupported flag, route mismatch and a false one-byte win on a refusal. The checker rejects a repeated raw digest within either split. Distinct digests cannot establish independence of related source families.

[Reference D2 reader](d2.py) uses the lead's protocol, including the U header revision announced before any candidate output. At -8 and -9 the exception count is u32 at byte offset 12. At U the frame length and raw CRC occupy offsets 12 and 16, with canonical unsigned LEB128 count from byte 20. The private inverse keeps only a circular buffer of p+q reconstructed words in addition to staged output. Slot i mod (p+q) holds word i−p−q just before replacement. Slots (i+q) and (i+p) modulo the same length hold words i−p and i−q. This proves the recurrence at the next step by induction from the p+q seeds, including equal lags. Keep all sums modulo 2^(8w). The reader checks exact field consumption, both CRCs, lag, width, position and exception bounds. It never imports the C implementation. This is a Python wire check, with no claim about process caps.

The first verification uses the already staged custom frames from the one evaluation. It records digests for each inverse and ten rejection checks per T1 custom case, with independently resealed malformed headers to reach structural checks beyond the outer CRC. Later offline runs rejoin the recorded digests only. Stock frame bytes and reader outcomes rely on the primary instruments. A valid-looking hash substituted consistently in every record cannot be disproved by a receipt-only replay. The immutable source and evidence manifest remains necessary.

For each matched setting, let a be total stock bytes, x the stock bytes on N's selected subset and y the corresponding custom bytes. The stock-byte share x/a times (1−y/x) gives this subset's contribution. Add the bypass difference divided by a for the total saving. A 2% saving if all bypasses tie would require stock-byte share ≥ 0.02 x/(x−y) for x>y, holding subset effectiveness fixed. That conditional threshold is a sensitivity calculation only. The reports also omit category 9 once, and each family in turn, with no refitting. Keep the primary ratio of sums unchanged.

Use `python3 -B research/native59/phase4i4bc/f/primary.py --split dev` under the guard. Use the fresh switch only for completed receipts. The one-time `--wire ABSOLUTE_STAGED_WIRE_PATH --save` arguments record the initial checks without overwrite. They never run codecs or create evaluation inputs.

### First development result

[Recalculated totals and inverse receipts](dev.json) comprise 4,680 logical conditions, including nine routed frame hashes checked directly against the D2 reference reader, 30 independent frame rejections and 12 malformed ledger rejections. The nine calls represent one family, three presets and three thread settings. Their three distinct bodies all have width 4, lags 6 and 2, no exceptions and a single observed worker. The primary panel therefore provides no direct exception-decoding or scaling test.

| T1 | M / R / R0 each | N | Stock bytes on the routed input | Their share of stock total | Share needed for 2% if bypasses tie |
|---|---:|---:|---:|---:|---:|
| -8 | 84,596 | 84,506 | 150 | 0.1773% | 3.33% |
| -9 | 80,081 | 80,021 | 120 | 0.1498% | 4.00% |
| U | 70,165 | 70,124 | 86 | 0.1226% | 4.20% |

Omitting cadence erases all three gains. Even replacing its entire -9 frame with zero bytes would fall short of the 2% target. No new or worsened inversions versus any of the three controls appeared here. Thirteen pre-existing increases at -8 and two at -9 remain. At U the measured 86 B stock archive divided by the recorded 6,534 B probe is 0.01316. A threshold of 1/8 is above this value and cannot have the required margin below the minimum. Despite the actual 45 B U archive, reject this initial development configuration for general use and for the proposed transfer under the two-family and U rules. This does not establish the performance of any revised design.
