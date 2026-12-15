# E4h1 • bounded LZ with distance residuals

**Development only.** This standalone byte buffer experiment has no
Kolmo entry points, registered IDs or delegated codecs. It uses no BWT,
external dictionary, model weights, third-party source or generated code
tables. The library exports `h4e_enc(in,n,dst,cap)` and
`h4e_dec(src,z,out,n)` with the shared Phase 4H signatures. The benchmark
driver must pay outer integrity and storage framing. Never identify the
result as codec 5, 18, 59 or as a compatible v12 archive.

**Scope and origin.** Written by Codex for Phase 4H, based on ordinary
LZ back-references, static binary prefix codes, shortest paths and the
published project contracts in [FORMAT §§17–18 and 21](../../../../FORMAT.md).
I read those descriptions, the acceptance rules, the behavioural baseline
and 4G inventory, with prior exposure to their results. I did not read
legacy implementation sources or copy a production coder, constants table
or test payload. This is a provenance declaration pending review. Keep the
repository licence. Data and witnesses below are original deterministic
generators, available with the code, all exposed.

The comparison with KLZ is byte alignment vs explicit entropy codes.
KLZH2 separates sequence counts, literal and match lengths, distances,
literals and extras with three recent offsets. KLZMA uses adaptive
matched-literal contexts and four recent offsets. E combines a content-
sampled distant index, a **joint run alphabet** and exact byte selection
among four **literal residuals after parsing**, then feeds the selected
transform and three codebooks back into a bounded second parse. Its
two-distance state is reset by epoch. No fallback can reach 18. The
parent's common controls are necessary to compare any actual native path.

## Wire and safety contract

All multibyte fixed fields are little endian, bit fields and canonical
prefix codewords are MSB first. Integer ranges below include both ends.

1. Magic ASCII `E4h1`, u32 original size matching caller n. Require
   18 < n ≤ 2^28 and 8 ≤ z < n. Epochs cover exactly 65,536 output bytes
   except the last, which covers the remainder. No epoch counter. Reject
   trailing input. Repeat registers start each epoch at a = 1, b = 4.
   Past output stays available across epochs, including stored epochs.
2. One mode byte. Mode 4 copies the whole epoch verbatim. Modes 0 through
   3 carry, in order, run, distance and literal entropy streams. Reject
   others. The three streams and mode together must occupy fewer bytes
   than the raw epoch. Every stream has its own u24 descriptor followed
   by exactly descriptor >> 2 bytes of table plus bit data. The low
   two descriptor bits specify the codebook.
3. Alphabet K is respectively 42, 30 or 256. Kind 0 uses unsigned 6, 5
   or 8-bit symbols without a table. Kind 1 stores one symbol byte and
   takes zero bits for each occurrence. Kind 2 stores K/2 bytes of
   lengths, earlier symbol in high nibble. Kind 3 stores a count byte
   then that many (symbol byte, length byte) pairs in increasing symbol
   order, lengths 1–15. Zero or omitted lengths indicate absence. Kinds
   2 and 3 require a complete, non-oversubscribed canonical tree sorted
   by (length, symbol). Reject symbols ≥ K. Extras immediately follow
   their own symbol in the same stream. After exactly the required
   symbols, every stream has 0–7 zero pad bits. No terminal state, EOF
   code, implicit padding reads or extra byte.
4. A run symbol t < 21 denotes literals, otherwise a copy. Let c = t
   modulo 21. For c < 8 use x = c. Otherwise w = c − 5 and x = 2^w +
   w extra bits interpreted as an integer. Length = x + 1 for literals,
   x + 2 for copies. Refuse overrun of the current epoch.
5. For a copy consume distance class k. Values 0 and 1 select a and b.
   Otherwise d = 2^(k−2) plus k−2 extra bits. Explicit d must differ
   from both recent entries. Require d ≤ bytes produced. If d differs
   from a, set (a,b) = (d,a). Append one byte from d back repeatedly,
   allowing overlap. Positive d and induction on position ensure all
   source bytes exist. A repeated distance can span epochs after being
   introduced again.
6. For a literal add its decoded residual modulo 256 to zero in mode 0,
   or to the byte a, 1 or 4 positions back in modes 1, 2 or 3. Use
   zero if history is too short. Registers stay unchanged. Prediction
   depends only on already reconstructed history, so subtraction at
   encode and addition at decode are inverse by induction. Terminate
   when exactly n bytes have been produced and all framed data consumed.

Reader acceptance is structural. Multiple codebook representations
can describe the same bytes. The caller must authenticate or checksum the
result as required by its containing service. A valid alternative payload
can reconstruct different bytes. The C primitive copies to caller memory
only at success. Encode returns zero for refusal, resource failure, short
capacity or no net compression. Decode returns zero for success, −1 on
failure. Both stage into a private n-byte allocation. A checksum-enforcing
caller must also stage uncommitted data through its integrity check.

## Search, objective and resource charges

At each three-byte start inside an epoch insert an absolute index in
65,536 heads and a 131,072-position link ring. Probe up to 12 earlier
positions less than 131,072 away. Also retain one previous position per
131,072 slots for sampled eight-byte values whose mixed low nibble is
zero. This samples *content*, with no uniformity guarantee. Validate
bytes rather than trusting hashes. Equal starts with awkward phase offsets
can retrieve distant copies. Retain first matching triple and longest
candidate. A match of length ≥128 stops chain exploration and skips
interior searches but all positions still enter the index. Repeat
registers provide two further probes limited to 128 each. A matched
triple may emit a shorter two-byte prefix. Ties follow source order with
strictly improving relaxation only.

The first parse uses 6, 5 and 8-bit fixed prices. The second uses its
predecessor's histogram-fitted prices and residual mode. At a copy,
add the run symbol price, distance symbol price and both exact extra
widths. Each probe considers all short endpoints and the largest
available endpoint in each longer class. For a literal add its residual
price and replace the previous literal run's price with its extended
price, or open a new run. Only one state survives at each position.
Long jumps restrict endpoints further. These prices are exact for
supported symbols of the frozen books. Unseen dense or sparse symbols
are provisionally charged 15 bits. An unused singleton alternative
inherits the fixed width. Refit all tables on the selected path before
writing, so unseen events are emitted legally and charged in full.
Neither state pruning nor refitting preserves global optimality.

Fit static Huffman by two minimum-mass removals and a parent insertion
per step, rejecting depths over 15. Prefer fixed width unless the full
table and rounded bit data strictly shrink, or use a single-symbol
table when it pays. Price four alternative literal histograms on each
path including table and pad, breaking mode ties by lowest index. No
second archive is built. Default always emits the refitted second path
or stores an epoch, then refuses an expanding full payload.

For an exact frozen objective a DAG vertex (position,a,b) has every
literal run and legal copy as an outgoing edge. A literal run's predictor
is fixed by position, a and the original prefix. Both registers and the
position after a copy are determined by its distance and length. The
future price thus depends only on that vertex. Every legal stream is a
forward path, so the suffix minimum recurrence gives the true optimum
of this additive objective. It excludes final refit and per-stream
rounding. At most O(n³) vertices and O(n²) choices apiece make a
direct solver suitable only for small inputs. The bounded C path is
linear for fixed epoch, chain and prefix limits. A coarse worst-case
node price bound is 45 bits per produced byte (literal singleton plus
its extras, or ≤72 bits per copy of ≥2), far below the 2^26 sentinel per
epoch. Each candidate ≥128 causes a skip by at least the longest probed
length. Thus even repetitive inputs avoid quadratic full-length scans.
New entropy tables cost O(K log K) per fit. Decoder uses at most 15
prefix decisions per entropy symbol. Entropy streams can be inspected
separately. Literal prediction, sequence alignment and overlapping
copies remain serial in this implementation. No parallel speedup claim.

Heap requests on this build, per simultaneous call:

* Encode `sizeof(Work) = 4,194,332` bytes plus n. Heads 262,144,
  ring and sparse table 524,288 each, offers 1,048,576, nodes
  1,310,740, path 524,296. No retention or competing encoder. A
  late refusal can spend both full passes and both allocations.
* Decode n bytes for private staging. No separate dictionary. The
  exposed interface requires caller input and destination, so charge
  at least n + cap beyond encoder heap and z + n beyond decoder heap.
  With the 2n+4,096 test destination that is 4n+4,198,428 encoder
  bytes before stack and allocator costs. These are requests, not RSS.
* Apple clang arm64 -O3 static frame report gives 12,240 + 6,256 +
  5,504 + 96 = 24,096 bytes on the nested encode fit chain and
  5,984 on decode, excluding library and caller frames. See
  [diagnostics](diagnostics.json). Allocator metadata, rounding, thread
  stack reservation, application buffers, checksum staging, transforms
  and concurrent workers must all be charged in an integrated path.
  No TLS, hidden input copy or internal worker. No cap negotiation or
  cancellation API. Neither physical peak nor #150 compliance is proved.

## Development results

See [predeclared plan](PLAN.md), [all cells](screen.jsonl),
[build and binary hashes](screen.json), [exact objectives](oracle.csv)
and [oracle manifest](oracle.json). The fixed 21 examples total
1,366,461 bytes. Each accepted payload includes all E overhead. A
decline counts as uncompressed n here, without an outer header. Results
are mechanism screens with related examples deliberately overrepresented.
There is no population estimate or product ratio.

| Arm | Accepts | Accepted bytes | Declined n | Charged B | Default smaller / equal / larger |
|---|---:|---:|---:|---:|---:|
| Default | 17 | 606,718 | 65,556 | 672,274 | 0 / 21 / 0 |
| Remove sparse index probes | 14 | 74,898 | 867,921 | 942,819 | 6 / 15 / 0 |
| Remove residuals | 17 | 616,412 | 65,556 | 681,968 | 3 / 18 / 0 |
| One parse | 17 | 615,321 | 65,556 | 680,877 | 5 / 13 / 3 |
| One parse without residuals | 17 | 621,881 | 65,556 | 687,437 | 6 / 13 / 2 |

All declines include empty, one byte, run-18 and uniform. Local-only
additionally declines all three far examples. Disabling features here
does not remove their workspace fields. Removing residuals changes
the winner selection while still accumulating all four histograms.
These compile-time switches isolate size effects, with no speed credit.

Additive default bits over 17 accepts are 1,088 frame + 248 mode +
1,584 boundaries + 4,936 tables + 120,843 run + 158,907 distance +
895,937 literals + 3,670,032 stored epoch data + 169 padding =
4,853,744. Length and distance extras stay in their respective streams.
No external models, restart seeds, final state or primitive checksum.
Each JSONL row also has repeat counts and distance and length histograms
indexed by positive integer bit length when accepted.

* Of 270,545 B gained by sparse probes, 270,244 come from the three
  deliberately distant cases. Only 301 B remain elsewhere. This is the
  strongest case for sparse access and the weakest basis for routing
  it universally.
* Residuals save 4,437 B on drift, 4,903 on stride4 and 354 on far-edits.
  The first two choose lag four. The latter also exercises last-distance
  prediction. With one parse, residuals save 6,560 B in aggregate.
  Repricing therefore interacts with residual choice by 3,134 B.
* Repricing saves 8,603 B net but loses **+3 B on prefix, +76 on
  far-220569 and +83 on far-edits**. Against one parse without residuals
  the first two also lose by 3 and 76. Default remains locked. A later
  encoder could retain both paths, compare post-fit charges and serialize
  just one. Budget an additional 524,296 B for a simple path copy plus a
  model and its memory traffic. The current screen does not test it.

### What the exact parser rules out

2,046 binary words of lengths 1–10 and 128 seeded words of lengths
11–16. Test bridge exports C paths, prices and predicted total. Python
recomputes each path independently and solves the full DAG.

| Objective | Exact bits | E bits | Positive regrets | Worst |
|---|---:|---:|---:|---:|
| Fixed | 128,913 | 133,191 | 1,082 | +16 |
| Pilot | 121,979 | 125,418 | 898 | +16 |

For the exhaustive lengths alone the worst regret is 14 bits on each
objective. The 16-bit observed maximum is a finite-screen bound only.
Worst witness `000111111001101` (one byte per digit value) costs
91 instead of 75 under both. A fixed-price optimum sends four literals,
then copies (distance,length) (1,5), (8,4), (3,2). The last edge cannot
be discovered from a triple at the final two bytes.

**Post-screen diagnostic.** [gap.py](gap.py) restricts the exact fixed
graph only where a nonrecent two-byte copy has no matching third byte.
The first attempted restriction removed all nonrecent two-byte edges
and failed the subset check. A longer candidate can be truncated, so
that restriction was invalid. The corrected graph contains every E path.
Thus exact ≤ restricted ≤ E, and the first difference is a lower bound
on regret forced by the missing edges. Across the same words this is
3,756 of 4,278 bits (87.8%), leaving at most 522 for all other pruning.
[All differences](gap.csv) include 10 forced and 6 remaining on the
worst witness. This explains a loss, without claiming the entire amount
can be recovered by a practical search. Test a low-cost two-byte index
before a larger state beam. Keep the sparse and residual controls.
These words are smaller than E's minimum payload and cannot validate
transfer to product cells.

## Checks and replay

The arm64 screen checks optimized and unoptimized C reads, independent
Python reconstruction, byte equality, SHA-256, exact additive accounting,
and default deterministic cross-build encode on accepts. On 360 targeted
flips all C/Python decisions and outputs agreed. 284 refused, 74 decoded
to different bytes, two to identical bytes. ASan and UBSan on a separate
35-case boundary and fault harness accepted 18, declined 17, rejected
609 cuts and 3,906 flips, and accepted 846 structurally legal variants.
Tests include allocation failures, exact and one-short capacity and
declared raw size, unchanged destination on refusal, retries and trailing
bytes. No TSan, physical hardware matrix, throughput, timing, large-S3
stress, cancellation, sealed validation or stock-reader compatibility
claim. No native eligibility or production route follows.

From the repository root, run one workload at a time through the project
guard. Stop if quiet status is uncertain or refused. Quick evidence check:

```sh
python3 -B research/native59/phase4cdef/guard.py nice -n 10 python3 -B research/native59/phase4h/e/verify.py
```

For a fresh authorized reproduction, supply a new existing absolute
scratch directory as D. The following are the individual inner commands
for a serialized guarded workload. Do not use an unguarded shell on a
shared Mac. The two checker modes in the original run used separate
scratch directories. Binary hashes identify those builds. Fresh build
paths or platform link metadata can change them.

```sh
set -eu
P=research/native59/phase4h/e
test -d "$D"
CFLAGS="-O3 -Wall -Wextra -Werror -pedantic" sh "$P/build.sh" "$D"
python3 -B "$P/check.py" "$D" screen
python3 -B "$P/check.py" "$D" oracle
python3 -B "$P/verify.py" "$D"
python3 -B "$P/gap.py" > "$D/gap.csv"
cmp "$P/gap.csv" "$D/gap.csv"
cc -std=c11 -Wall -Wextra -Werror -pedantic -g -O1 -fno-omit-frame-pointer \
   -fsanitize=address,undefined -fno-sanitize-recover=all "$P/san.c" -o "$D/san"
"$D/san"
```

`verify.py` checks pinned script/source hashes, evidence digests,
accounting and objective bounds. It compares the optional reproduction's
rows byte for byte. Generated rows depend on the recorded Python random
implementation. Neither checker touches historical panels or frozen
packages.
