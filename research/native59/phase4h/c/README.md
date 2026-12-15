# C · Successor predictions and interleaved entropy coding

**Result.** On eight exposed, generated development inputs, redistributing
the *same* prediction events across four states costs 85 B compared with one
state. Switching the one-state coder to a 32-bit arithmetic interval adds just
6 B. The strongest leverage is the representation and table policy. Keep
H4C1 as a falsifiable experiment, with no promotion or throughput verdict.
Neither these traces nor the private fallback are product comparisons.

## Hypothesis and scope

The earlier [KRANS trial](../../phase4g/k/README.md) already used eight
states and investigated staging. Instead of another scheduling change,
test whether a short list of last-successor guesses can provide both a small
rank alphabet on structured data and cheap exact repeats, without sorting or
a bitwise predictor. Three contexts share one literal table across the entire
block. Consecutive top-rank hits escape as a dyadic length and suffix digits.
The suffixes and symbols occupy a **single** interleaved byte stream.
The predictor maps are updated from restored bytes and may collide. A
collision never causes a false copy because the writer verifies every byte.
Distances are implicit. There is no retained dictionary or indexed offset
stream in this arm.

Original C and Python written for this research by Codex on
`0d80020ebb3f464f3362a2a93b87edede04765db`, subject to repository licensing.
Exposure includes the supplied programme, repository independence and
acceptance documents, 4G K results/design, historical regression summaries
and public literature. No production or mirrored codec sources, downloaded
code, weights or tables used for this implementation. Independent provenance
review remains open. The odd multiplier is floor(2^64 / golden ratio).

* [Duda, Asymmetric numeral systems, v2](https://arxiv.org/abs/1311.2540),
  §2 and p. 12. The streaming divisibility condition informs the state interval
  below. Normalization policy, predictor design and staging are local choices.
* [Giesen, Interleaved entropy coders](https://arxiv.org/abs/1402.3392), §3,
  especially p. 7. A deterministic interleaving avoids per-lane lengths.
  Prediction still depends on prior output. The paper's independent models
  and order-zero speeds do not justify a speed projection for this loop.
* [Lin et al., Recoil](https://arxiv.org/abs/2306.12141), p. 1.
  Restart state and symbol positions would allow rANS resumption. Here they
  do not recover the successor maps. Exclude extra restarts pending evidence
  that rebuilding or storing those maps pays.

The size goal for the wider study remains ≥2% smaller complete archives
against each baseline plus the specified performance and memory goals.
This subexperiment isolates code length. It cannot establish any such gate.

## Wire and invariants

* `H4C1`, precision byte b in 10..14, lane count 1/2/4/8, uint32 little-endian
  uncompressed length n in 1..2^28, equal to the caller's exact supplied n.
  Ordinary candidate emits b=12, lanes=4, only when z<n. A zero encode length
  means decline. The decoder also accepts diagnostic expansion trials.
* Four sparse CDFs in order of previous event class, then literal. Each
  starts with uint16 little-endian count, then strictly increasing byte
  symbols. Each except the last carries a positive frequency as minimal
  base-128 little-endian groups, at most two octets, bit 7 for continuation.
  The last takes the positive balance to 2^b. Empty models have no symbols
  and cannot be read. For generation, repeatedly pin a positive count
  with scaled mass below one to one slot, removing its mass and one slot
  in symbol order. When a sweep makes no change, round cumulative shares
  in the remaining mass to nearest with half ties upward. Gaps are then ≥1.
  Only the model and observed trace need agree for decoding. Reader checks
  do not require that every supplied symbol occurred or the sender used this
  particular estimator.
* A rolling 64-bit register r initialized to zero contains the last eight
  bytes, newest least significant. The candidate list, in priority order,
  contains the most recent successor of each of four keys, then r mod 256.
  The keys are the high 18 bits of r times 11400714819323198485 modulo
  2^64, high 17 bits of the same product using only the low 32 bits of r,
  low 16 bits of r, low 8 bits of r. Maps are separate and initially zero.
  After each byte overwrite all four entries and shift that byte into r.
* An unmatched byte is event 0 with a literal in table 3. Events 1..4 use
  the previous byte, one-byte, two-byte, four-byte guess respectively.
  Choose the first match in priority order. A maximal run of 1..65535 matches
  of the eight-byte guess encodes tag 5+floor(log2 length), then its low
  tag−5 bits uniformly. The guess is recomputed for **every** byte. Adjacent
  run events require a full preceding run. The tag CDF index is 0 initially
  and after a literal, 1 after any secondary hit, 2 after a run.
* Following the tables come uint32 little-endian states in lane order, then
  all renormalization bytes. Event i uses lane i mod lanes for both symbols.
  Push events backwards and each auxiliary symbol before its tag. Each
  state starts at L=2^23. For cumulative offset a, frequency f and precision
  d (uniform extras use a=suffix, f=1, d=suffix width, skipping zero width),
  prepend low bytes and shift the state right by eight until x < f·2^(31−d).
  Set x' = floor(x/f)·2^d + a + (x mod f). The pre-map x lies in
  [f·2^(23−d), f·2^(31−d)), so L ≤ x' < 256L. Invert by selecting the
  interval at x' mod 2^d, reconstructing f·floor(x'/2^d) plus the within-
  interval remainder, then appending bytes until x ≥ L. Exactly n bytes must
  restore, all lanes must finish at L, and no input may remain.
* Input, output and declared sizes must be valid and disjoint. C validates
  fields, run bounds, rank priority, terminal states and consumption. It
  commits output only on success. This primitive has **no integrity hash**.
  Other well-formed sequences can be produced by corruption. Require the
  enclosing integrity check before commitment. No v12 identity or migration.

## Work and memory

Predictor construction costs one serial forward pass plus zeroing and
normalization. The next pass traverses k ≤ n events backwards. Each event
has at most two transitions, each emitting at most two bytes since d≤15.
After loading event i, four bytes become free, so the descending byte cursor
can occupy the same 4n-byte allocation without touching lower events.
Final output copies the table, lane states and renormalization bytes only
on success. A declined noise trial still pays predictor construction, the
entire tape, modeling and reverse coding. The reader reconstructs one
causal stream into n bytes of staging and copies after validation. The
bounded alphabet makes both passes linear in n, with up to 256 sweeps over
one row for pinning. Worst-case header including states is bounded by
10+8+3·(3·21+256)+32 = 1007 B. No extra reverse buffer or per-lane offsets.

For this ABI the predictor occupies 459,016 B including history. Peak
explicit heap requests are 4n+459,016 B on encode and n+459,016 B on decode.
No TLS or retained allocations. Per concurrent call also count caller input,
output capacity, allocator and stack. The encoder has 4,096 B each for
counts and CDFs and a 1,024 B header. The reader reserves 65,536 B for the
four slot arrays even with smaller b, plus 4,096 B for CDFs, pointers and
state. At b=12 only 16,384 slots are addressed. These object sizes exclude
compiler frames, register spills, allocator overhead and physical peak.
Every byte entails four map writes in each direction. Run extraction removes
entropy transitions, never the map updates. No state parallel speed claim.

## Protocol and complete costs

The bounded wave fixes the seed `kolmo-phase-4h-C-v1`, eight generated
families in [panel.py](panel.py), six rANS configurations and five controls
per family. All 88 rows including losing trials are in [panel.csv](panel.csv).
They are permanently exposed. The C driver exports a frozen event tape
(tag byte then little-endian uint16 argument), retaining all attempted bytes.
An independent Python recurrence regenerates each C payload from that tape
and its CDFs, while [ref.py](ref.py) decodes via CDF bisection. Control
readers recover both tape and raw bytes. The harness compares bytes, input,
tape, wire and restored SHA-256 digests as applicable. C checks short, exact
and oversized slices, retry, truncation, trailing bytes, unchanged failure
buffers and public declines. Python checks four malformed variants per
rANS payload. Separate integration evidence is needed for faults,
concurrency and cross-architecture qualification.

* `H4A1` and `H4H1` in [controls.py](controls.py) reuse exactly the b=12
  normalized tables and trace. Replace the lane byte with form 0. Arithmetic
  coding uses a half-open 32-bit interval with pending underflow bits,
  finishing at its lower endpoint with a 32-bit termination charge.
  Canonical Huffman builds a tree on normalized masses, resolves equal
  subtrees lexicographically, orders by length then symbol, and uses zero
  bits for a singleton. Both use MSB-first bits with zero pad. Huffman pays
  the same table bytes by design, without a separate length-only header
  optimization. This tests code lengths, with no native speed inference.
* Arithmetic form 1 pools the three tag tables into table 0. Form 2 replaces
  all grouped high-rank hits with singleton hits. Refit probabilities in
  these two ablations. Both use the same fixed header, literal alphabet and
  CDF serialization. `H4R1` is raw with a 4-byte little-endian n. The
  `min_with_raw_B` column selects the smaller serialized diagnostic trial
  or raw after full trial work. No extra selector needed because the magic
  differs. Ordinary h4c_enc instead requires z<n and delegates any raw
  envelope to its caller.
* Total bits = 8·(fixed_B + tables_B) + coded_bits + terminal_bits + pad_bits.
  No extra seed, restart, checksum or external-length savings. Uniform
  bypass bits already enter the entropy stream. Do not add them again.
  `h0_bits` measures empirical H0 on input bytes. `fitted_bits` and
  `normalized_bits` price the events under their empirical and transmitted
  models, respectively, including the suffixes. `held_half_bits` freezes
  add-half probabilities on the first floor(T/2) transitions and prices
  only the rest including unseen symbols over full alphabets. This is an
  exposed conditional diagnostic, independent of serialized costs. The
  first half is not charged in this column. Neither estimate is a bound.

| Trial | n=114,691 B, all trials B | With H4R1 fallback B | Table B |
|---|---:|---:|---:|
| rANS 1 × 12 | 23,272 | 22,725 | 1,981 |
| rANS 2 × 12 | 23,299 | 22,745 | 1,981 |
| rANS 4 × 12 | 23,357 | 22,787 | 1,981 |
| rANS 8 × 12 | 23,471 | 22,873 | 1,981 |
| rANS 4 × 10 | 23,330 | 22,753 | 1,935 |
| rANS 4 × 14 | 23,384 | 22,815 | 2,009 |
| Canonical Huffman | 25,327 | 23,834 | 1,981 |
| Arithmetic | 23,278 | 22,730 | 1,981 |
| Pooled arithmetic | 23,787 | 23,244 | 1,840 |
| Singleton arithmetic | 23,276 | 22,728 | 1,902 |
| Raw | 114,755 | 114,755 | 0 |

* The main four-state configuration has 28,332 events and 49,111 actual
  entropy transitions, including 18,327 literals. Its fitted 169,451.59 bits
  increase by just 8.91 bits under normalization. Count 169,344 emitted
  renormalization bits, 1,024 state bits, 640 fixed bits and 15,848 table
  bits. Terminal states contain information. Fewer renormalization bits
  alone do not demonstrate a better representation. Higher precision loses
  27 B through table and entropy changes, lower precision saves 27 B.
* Public C accepts six families. Tiny 1→36 and noise 8192→8743 decline. On
  noise the tables cost 532 B, despite a fitted input budget near raw.
  With the same arithmetic coder, separate contexts save 509 B in total
  after an extra 141 B of tables. They lose 4 B each on drift and noise.
* Singleton arithmetic beats grouped by **2 B**, despite 133,018 versus
  49,111 transitions. JSON favors runs by 48 B. Sparse and skew lose 24 and
  29 B with runs. Even 65,538 zeros favor singletons by 2 B since an
  all-certain singleton table uses zero symbol bits. Reject unconditional
  grouping as a size improvement. Next test a compact table (bitmap for
  dense escapes, support-only singleton form) and charge any selection flag.
  The noise case bounds what even perfect coding can save on the frozen
  trace. Reconsider extra states only with admissible speed evidence.

## Reproduction

From the repository root via the guard, serialized with other permitted
work. The local wave used the lead's guarded development serializer and
requested nice 10, which the host denied. Darwin arm64, Apple clang
21.0.0, Python 3.15.2. One worker. The optimized trial and ASan/UBSan
transcripts match SHA-256
`2424b485d7b85d3c0674e3ab2ebb176bd590903fd4714244dba63b30610e06fe`.
Local binary hashes identify these builds only. Relinking and archives can
vary by host or toolchain. Optimized trial
`21ee632419ece1d8e181e498e4183011d75fd8b73fc1e9153afdef2119058610`,
sanitized trial
`261a1cf57feac29d542f24a72c14beff4e0f4fd9cbec6a4d06b671c1ec86837f`,
smoke archive
`77b9a7f22c3c9ebd1ba926e99ee5056a38ac380766a07073541bbca56f07852f`.
No timing, hardware comparison, TSan or cancellation claim in this panel.

```sh
g=research/native59/phase4cdef/guard.py
c=research/native59/phase4h/c
python3 -B "$g" nice -n 10 sh "$c/check.sh"
CFLAGS='-O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer' \
    python3 -B "$g" nice -n 10 sh "$c/check.sh"
```
