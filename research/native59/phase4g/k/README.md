# Exact KRANS writes and integer tile planning

Research only, based on d9377d62. Generated development inputs, untimed.
No production edits, new wire IDs, budget changes or promotion. The work
uses Kolmo's own Apache-2.0 sources by Adnane Aqartit and contributors,
including the Phase 4D frame and heap probe, Phase 4B transform, Phase
4CDEF KRANS differential and the experimental KRC1 reader and writer.
[generate.py](generate.py) makes private translation units in temporary
storage. [check.sh](check.sh) verifies the input blobs for each modified
algorithm and exercises the unchanged readers. No external codec code.

## Exact KRANS emission

[exact.c](exact.c) keeps the old bound and estimate at the public-equivalent
entry. The private entry accepts a smaller physical slice, distinguishes a
valid but oversized payload with SIZE_MAX, and still checks the stock
worst-header rule. The model, normalization and reciprocal calculation come
from stock. The frequency table takes at most 513 bytes (one top symbol,
256 varints of at most two bytes). With eight little-endian states and seven
five-byte varints the local header needs at most 580 bytes.

1. Count renormalizations in eight independent descending chains, consuming
   the last partial group first. Emit nothing. For n at most UINT32_MAX each
   lane has at most 2^29 symbols, hence at most 2^30 word bytes.
2. Construct the exact final header locally and prefix-sum the measured
   lengths. Reject an insufficient slice before the first destination store.
3. Replay the identical recurrence over the same immutable input. By
   induction each symbol in each lane has the same incoming state, frequency
   and renormalization decision as on pass one. Starting at the exclusive
   prefix end, each write decrements by two. Each lane ends exactly at its
   own start. This eliminates the previous tail compaction and its suffix
   writes. The disjointness check uses integer addresses on a flat 64-bit
   host. Callers must supply real ranges and immutable input. Empty inputs,
   nulls, overlaps and counts above UINT32_MAX decline.

The cost is **two recurrence passes** on successful multi-symbol payloads.
One unrolled group exposes eight independent states per pass, compared
with the previous one-lane strided pass. This is a source-level property.
Branch costs, compiler scheduling, actual instruction parallelism, cache
effects, stack high water and speed have not been measured. The table and
state are per-call automatic storage. The prior limit estimate remains an
estimate, including the singleton bypass. Failure now leaves the output
unchanged even where stock exposed a partial table. This stronger contract
applies to the private primitive only. Discard enclosing frame output on
failure.

## Two callers

- **P4B1.** Compute STATIC, DELTA or MEAN symbols from the original block
  for each pass. MEAN uses the same rounded average of the previous three
  bytes, with the first three left unpredicted. A full raw slice that cannot
  fit the payload falls back to raw. A shorter slice that cannot fit it
  fails. This removes the materialized differences and the KRANS destination.
  Other methods, including sorting and copy recovery, are untouched. The
  original heap admission estimate is still required.
- **KLZH2.** The literal stream has already been emitted before any rANS
  code-stream trial. Where the original bound fits in n+16 bytes, borrow
  that now-dead storage and copy winners directly to the output from there.
  Otherwise retain the original t2 allocation and copy path. All trials
  retain the original estimate, winning margin and destination capacity.
  This does not remove the Huffman buffer or thread-local parser cache.

[panel.c](panel.c) compares stock, previous pack and integrated exact paths
as modes 0, 1 and 2. A fresh thread per measurement permits observing live
requested bytes before TLS destructors and confirming zero after joining.
Only one call at a time uses these test counters. Traced translation units
include KLZ, KHUF, KRANS, frame, sort, inverse and parallel support.
An unexpected KLZ realloc aborts the harness. These generated KLZH2 inputs
are at most 128 KiB and use a single encoder worker. Separate barrier tests
exercise the primitive with 2, 4 and 10 disjoint calls. Caller buffers,
tester copies, runtime, stacks, allocator overhead, physical footprint and
other concurrently resident memory are excluded from the heap counters.

A positive fault number denotes a separate experiment at the first removed
outer allocation in the stock and previous paths. The exact path has no
such allocation and receives no injected failure. Injecting by the same
ordinal there could fail an unrelated allocation. These are expected
behavioral differences under pressure. A dash is an absent frame, never a
zero-byte successful encoding. KLZH2's overhead checks can reject a capacity
equal to the final payload. Every successful row is stock-read and checked
both by byte comparison and by separately hashing the restored bytes.

## Integer width search

[narrow.c](narrow.c) operates on the experimental KRC1 wire. The existing
CPU planner already prices 19 predictors and 33 widths independently per
256-word tile. On that wire it cannot be beaten in size by another search
of the same choices. The new search checks width zero and present bit
lengths in ascending order. Between them the exception count is constant
and the packed size cannot decrease. A width with packed bytes at least
the current best ends the scan. Strict improvements preserve ties.

For tiles of at least 128 words a 64-word prefix can reject a predictor.
At width w, charge ceil(words × w / 8) plus five bytes per exception seen
so far. Unseen words can only raise that cost. If no width can strictly
beat the incumbent, skip the remaining residual calculations for this
predictor. Zero cost ends the whole search. The control rounds each bit
length up to the next multiple of eight before applying the same algorithm.
This isolates byte-aligned widths while preserving predictors, patches,
headers, CRCs and raw fallback. It is a restricted control, not a competing
production codec. The generated cases cover modular wrap, step changes,
sparse exceptions, mixed strides, raw noise and trailing bytes. No claim
about graph leaves, order-conditioned magnitude coding, or sub-256-word
width changes follows. The latter would require separate framing or a
reader change.

## Other opportunities reviewed

- KHUF chunk scratch currently requests KHUF_BLOCK_MAX + 1024 bytes even
  for a short final chunk. A private m + 600 trial would meet the existing
  block writer's capacity contract. Check final-chunk and allocation-failure
  behavior before relying on a smaller request.
- KLZ's retained hash tables can dominate eliminated KRANS storage. A useful
  follow-up is to compare reuse and bounded eviction across multiple calls
  per thread, including destructor and partial-allocation paths.
- KPackBits and KLZW rebuild exact container streams. Preserving explicit
  headers, clear codes, exceptions and tails constrains transforms. A smaller
  raw stream alone would not establish a smaller reversible representation.
  KHash changes would need independent compatibility and distribution tests.

## Untimed results

[Machine transcript](evidence.txt) from Darwin arm64, Apple clang
21.0.0, source integrated at 182027a2. Both optimized and ASan/UBSan
replays completed with exit status zero and byte-identical output.
The integration run of [race.sh](race.sh) separately instrumented the
exact KRANS primitive and its disjoint caller with ThreadSanitizer.
At 2, 4 and 10 simultaneous calls every output and stock read matched
the [reference rows](../../phase4cdef/krans-pack/concurrent.csv), with
zero internal packed heap requests. This does not cover KLZH2 buffer
reuse or KRC1. The optimized and ASan/UBSan transcript SHA-256 is
`afaf577dff6165c62c98153aa71ee7ba901317d09df9e02eff68034ead6e4dc7`.
The first seven lines contain the original differential, concurrent
results and additional buffer tests. The two CSV sections contain every
new full-frame trial including failures, then the KRC1 panel. The final
line confirms the short-length sweep. In the frame section, method is
meaningful only for successful P4B1 rows. Omitted destination bytes sum
the eliminated requests within a call and are independent of peak heap.

- All 8,173 previous comparisons passed, with 2,412 successes, 5,761
  matching refusals and 1,149 separately injected, expected differences.
  All 33 prior frame results, including SHA-256 where available, matched
  [the saved reference](../../phase4cdef/krans-pack/evidence.csv).
  The simultaneous disjoint tests observed zero internal heap requests
  at 2, 4 and 10 calls. On 273 additional contracts the prior encoder
  changed a suffix byte in 249 cases. The new encoder changed none.
  The 171,900 non-singleton symbols in this set imply 343,800 recurrence
  steps for one successful encoding per case, versus 171,900 previously.
- The 60 normal full-frame conditions produced 32 successes and 28
  matching refusals per implementation. All 16 additional outer-fault
  conditions declined in modes 0 and 1 and succeeded in mode 2.
- At bound capacity KLZH2 avoided 31 of 38 destination requests (185,185
  cumulative bytes). All seven other trials came from the 750-byte
  periodic input, which exercised the allocation fallback. Peak and
  retained requested bytes were unchanged on the entire non-fault KLZH2
  panel. The small skew case at level 7 retained 1,048,640 bytes until
  thread exit in each mode. No memory reduction is claimed there.

| Complete frame at returned capacity | Frame bytes | Stock peak B | Previous peak B | Exact peak B |
|---|---:|---:|---:|---:|
| P4B1 static skew, 3,000,000 bytes | 406,370 | 9,375,832 | 3,375,800 | 0 |
| P4B1 walk, first difference | 38,179 | 271,168 | 140,064 | 0 |
| P4B1 walk, three-byte mean | 33,113 | 271,168 | 140,064 | 0 |

All KRC1 exact plans and frames matched stock across nine generated
panels and every input length from 0 to 1,031. The nine panels produced
216,513 bytes in total, versus 272,914 for byte-aligned widths. Noise and
zeros tied. Noise expanded from 65,539 to 65,955 bytes in both controls.
The exact planner evaluated 1,834,266 residuals versus 2,802,348 for stock,
and priced 51,458 widths including prefix checks versus 366,168. The
prefix rejected 3,506 candidate predictors. Noise, mixed4, bursts and
alternating saved no residual evaluations. Counting fewer prices omits
the added bit masks and branch costs. KRC1's threaded entry falls back
to serial below 1 MiB, so these are serial numeric checks. Each large
panel row also rejected one-byte truncation, insufficient decode capacity
and a mutated last byte. Every length checked the stock bound-minus-one
encoder refusal. This is evidence for preserving local bit widths, with
no size gain over the existing KRC1 search.

## Replay

Run from the repository root when the Mac is clear for untimed work.
Use the shared development serializer if other lanes are active. Preserve
assertions in both C and Python. The harness cleans up its private build
directory. To check the transcript independently on this host, run
sequentially as follows.

```sh
set -eu
g=research/native59/phase4cdef/guard.py
k=research/native59/phase4g/k
out=$(mktemp -d /tmp/kolmo-k-replay.XXXXXXXX)
python3 -B "$g" sh "$k/check.sh" > "$out/opt.txt"
cmp "$out/opt.txt" "$k/evidence.txt"
CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer' \
    python3 -B "$g" sh "$k/check.sh" > "$out/san.txt"
cmp "$out/opt.txt" "$out/san.txt"
python3 -B "$g" sh "$k/race.sh"
```
