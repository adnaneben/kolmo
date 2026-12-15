# PDF stream allocation and repeated analysis

**Research only.** Compare the integrated PDF route at
`8e2d15029a09eebb9060f473a774c944774304c8` against
[the previous reservation](../../phase4cdef/pdf-budget/README.md) and
[the two-way settings table](../../phase4cdef/pdf-repeat/README.md).
Keep the new rule for development. Reject unconditional retry. The historical
**93 misses remain unexplained**. These controlled inputs neither identify them
nor establish representative coverage.

## Complete frames

[Anchor rows](evidence/anchors.csv) include the header, index, plan, nested
frame if any and checksums. Values below are bytes, T1 at the same explicit
512 MiB on both sides. The separately linked stock reader restored every
byte and refused a memory limit one byte below each frame's declaration.

| Case | Default −3 | −U | Stock −Ue | Previous reserve | In-scan fit | Stock → fit declaration |
|---|---:|---:|---:|---:|---:|---:|
| One page, two attachments | 28,625 | 17,845 | 17,845 | 708 | 708 | 33,554,432 → 61,539,104 |
| AB | 28,119 | 17,483 | 17,483 | 401 | 401 | 33,554,432 → 61,539,104 |
| BA | 28,120 | 17,499 | 402 | 402 | 402 | 61,539,104 → 61,539,104 |
| AC | 52,462 | 30,727 | 30,727 | 30,727 | 482 | 36,591,392 → 94,906,304 |

A is highly compressible zero fill, 1,305 bytes stored. B contains regular
synthetic invoices, 80,987 bytes stored. C repeats the same text twice and
occupies 162,040 bytes. The page contains A then B under an EmbeddedFiles
name tree. AB, BA and AC are scanner wrappers. These cases share content and
cannot count as independent wins.

- The previous reserve experiment retries an entire layout with a trial
  callback that discards inflated content larger than half the allowance.
  On AC it rejects **both** streams. Coverage falls from 1,305 to zero,
  the frame ties and it does four successful inflations and three setting
  searches instead of two and one. The new half-allowance veto retains
  the first stream, avoiding the extra scan but still tying.
- Removing that veto lets C alone fit. Reusing the live second inflation
  takes one extra exact search versus stock and one fewer versus reserve.
  Both this and the page still require an additional census. The page's
  two inflations process 2,011,295 bytes versus 4,022,590 for reserve.
  AC inflates 2,698,795 versus 5,397,590. These are operation counts.
- PDF admission adds real decoding obligations. On AC the reader now has
  to decode a 1,376,483-byte PDX1 and regenerate the 162,040-byte stream
  from 1,375,000 bytes, with 2 MiB of reported inverse scratch. A smaller
  file can cost materially more memory and work. No timing evidence.

## Intervention

[Generate](overlay.py) the modified translation unit only in scratch.
The full-frame caller remains pinned, including its census, recursion guard,
nested coder, final comparison and declarations. [Policy](policy.h) operates
inside a single forward scan. Two independent tests govern displacement.

1. Only consider a blocked second successful inflation when exactly one
   exact record was kept, covering less than 1/8 of the input, and the
   second alone would reach 1/8. Require the standard 1,024-byte gate,
   full settings, no keep trial, two direct lengths with literal single
   Flate filters, no other gated stream in a confirming census and no
   later stream marker. Exclude detected JPEG, LZW, fonts and prior
   reconstruction. Require the new body to fit both the existing writer
   allocation and the original layout allowance.
2. While the first recipe and body are still intact, ask main's
   `find_setting` for a positive byte-exact match. On failure retain the
   first record. On success reset both writer positions and the rebuilt
   counts, then use the original recording path. No speculative KReflate,
   no saved copy of the layout and no second full forward call. A stream
   accepted here strictly increases the stored byte count and preserves
   the number of replacements. Which individual stream was kept changes.
   `matched` includes the displaced match. Search charges are retained.
   Nothing later can be crowded out because of the terminal check.

The terminal test intentionally misses legitimate documents. It avoids
assuming a later stream would be unhelpful, even for indirect or damaged
dictionaries. It also means a useful suffix containing another tiny stream
can veto a win. More ambitious allocation over many objects remains open.
The checks use byte heuristics, with the dictionary limited to the preceding
2,048 bytes after the nearest object marker. They do not resolve the object
graph, escaped names, indirect references, updates or arbitrary filter arrays.

The two-way table from the prior study stores only successful zlib/stored
settings. The new slot also remembers **one successful KReflate diff up to
256 bytes**, following confirmation of exact consumed and raw lengths,
raw byte equality and budget fit. KReflate itself has already proved its
reconstruction. A hit requires equal lengths, equal mask, a fresh successful
inflation, room including the diff and a full comparison of compressed
bytes. The old unsigned setting-search work charge is replayed. No negative
results or borrowed pointers are cached. Dictionary-sensitive font handling,
trials and record writing run again. The slot stores the original diff before
font processing. All repetitions still have a record and pay for reconstruction
in the reader. There is no new decoder, format, side data or cross-file state.

## Where the stock route spends work

- At −Ue the route considers PDFs from 64 KiB through UINT32_MAX with
  `%PDF-` in the first 1,024 bytes. Its dictionary census requires eligible
  stored bytes × 256 ≥ file size × 51 and at least as much as other DCT.
  This census skips ASCII armour and uses a direct length or the next
  endstream. The forward scan separately recognizes eligible zlib headers,
  validates inflation and Adler-32 and skips successfully consumed bytes.
  Finding a matching filter name does not guarantee a rebuild. Conversely,
  a direct layout probe can inflate zlib under a misleading dictionary
  which the full route would never admit. Gaps, object numbers, xrefs,
  trailers and unhandled image, attachment or encrypted data remain bytes.
- Header, block shape, strategy, level, memory level and window constrain
  exact trials. Stored blocks are a separate shape. When a setting fails,
  normal first fit may call KReflate, subject to diff cost, raw/consumed
  equality and the remaining allowance. The 24 MiB inflation ceiling,
  work and waste cutoffs remain. The layout accounting starts at file
  size, subtracts replaced bytes, adds transformed content and charges
  reconstruction diffs and LZW parameters. It excludes other recipe
  overhead. The normal allowance is 8 × input + 1 MiB, tightened to 1/8
  of an explicit memory limit. A table hit still consumes its work charge.
- LZW reads EarlyChange, validates parameter bounds and re-encodes for
  equality. KJPG is gated by JPEG signature, suitable DCT dictionary,
  restart intervals, a reference compression test, memory and record cost.
  A JPEG with no restart interval, smooth content or truncated data need
  not be replaced. Type 1 uses a reversible eexec/charstring transform
  after a dictionary and byte check. sfnt/CFF use the font callbacks and
  their own layout checks. No new codec for ASCII85, RunLength, JBIG2,
  JPX, CCITT or arbitrary filter chains is introduced. The proposal does
  not infer image pixels, font semantics or attachment media type.
- The caller requires at least 1/8 rebuilt stored coverage across Flate,
  JPEG and LZW. It checks layout, explicit memory and nested codec limits.
  Ultra caps nested blocks at 2 MiB and nested coding at 256 MiB, further
  constrained by caller settings. Ordinary coding is tried against the
  candidate's size minus one. A smaller ordinary frame wins, and failure
  to establish the comparison also declines the route. The reader checks
  plan flags, nested size, raw size, scratch, memory and checksums. Parallel
  reconstruction needs additional per-worker scratch and batch buffers.
  The single-stream wins give no evidence for multi-block scaling.

## What the controls cover

[Layout evidence](evidence/layouts.csv) records 63 cases under five policies.
`first` is the instrumented current forward pass, `reserve` the prior second
pass, `repeat` the two-way table alone, `half` the in-scan candidate with a
half-allowance veto and `fit` the in-scan candidate without that veto.
The last two both include the diff slot. These direct checks omit JPEG
and font callbacks. All 315 layouts passed independent stock inversion at
exact size and refusal at one byte short with sentinels intact. Across those
cases fit never reduced either rebuilt Flate stream count or stored bytes
versus first fit. Every unchanged decision had identical PDX1 and public
statistics. The stock −Ue *frame* comparison remains essential.

| Generated control | Stock setting searches | Two-way only | Fit | Stock → fit KReflate analyses |
|---|---:|---:|---:|---:|
| Flushed × 13 | 13 | 13 | 1 | 13 → 1 |
| Alternating exact and flushed | 16 | 10 | 3 | 8 → 1 |
| Repeated sync-flushed invoices | 3 | 3 | 1 | 3 → 1 |
| Two colliding stored streams × 16 | 32 | 2 | 2 | 0 → 0 |
| Three colliding stored streams × 10 | 30 | 30 | 30 | 0 → 0 |
| 48 unique streams | 48 | 48 | 48 | 0 → 0 |
| 600 streams, 3,335,307 input bytes | 600 | 2 | 2 | 0 → 0 |

- The six pinned public files gave **zero hits** of either type. All
  36 searches and 96 setting trials remained. The original 22 synthetic
  diagnostics and six public cases are cross-checked against their
  [two-way records](../../phase4cdef/pdf-repeat/evidence/ways2.csv).
  These repeats are engineered. No estimates of natural prevalence.
- Three-way churn still caused 57 failed comparisons, up to 467,571
  bytes compared on 248,346 input bytes. Two-way churn needed 61
  comparisons for 30 hits. Counting full lengths gives an upper bound
  of three times input for two settings ways plus one diff slot, since
  successful inflation skips its input. These counts exclude other work.
- With rejected trials the work-stop case still stops after 76 of 100
  streams, charging 80,434,980 against 80,136,696 before the next test.
  Identical data produced three Type 1 records under six alternating
  dictionaries. Damaged Adler bytes do not hit. Equal inflated data at
  different zlib settings does not authorize a match. All 600 records
  in the large stress case remain in the 9,277,115-byte PDX1.
- AB and BA fit both streams at body size 2,011,457 and one byte above.
  At one below, AB swaps, BA keeps B. Nonstandard gate, mask, explicit
  trial, small limit, third stream, misleading filter array, mismatched
  length, indirect reference and mixed dummy DCT are conservative declines.
  This sacrifices old reserve coverage on some wrappers including the
  indirect and mismatched length cases. The fallback preserves **stock**
  coverage, with no promise of matching every speculative retry.
- [Attachment checks](evidence/attachments.csv) used Poppler to verify one
  page and two exact payloads apiece in three generated PDFs. All other
  generated cases are scanner fixtures, including a concatenated mixed
  input built from public fixtures and repeated streams. Their PDF object
  graphs need not be valid.

## Reading the evidence

`stored` and `expanded` are kept Flate bytes. LZW and JPEG use separate
columns. `scans`, `inflates`, `searches`, `trials`, `krf_calls` and `work`
sum operations across passes. `blocked` counts gated successful inflations
failing the ordinary layout check, before any swap. `extra_census` excludes
the stock caller's census. `work_limit`, `layout`, `pdx` and `scratch`
describe the final forward pass, even if the full caller later declines
the route. `pdf` indicates the final PDF frame in encode runs only.
Uninstrumented stock encodes leave internal fields empty. The probe is a
single-call tool. Telemetry is process-local, unsuitable for concurrent
outer calls. Worker counts refer to the requested library threads.

The candidate state is 1,080 bytes on arm64, including 768 bytes of prior
settings entries, one 304-byte diff slot and the first marker offset.
The state is automatic and cleared per scan. All instrumented modes reserve
it, even with reuse disabled. No cache heap allocations. `writer_capacity`
is the maximum end-of-pass sum of recipe, body and final writer capacities.
On the page it falls from 4,198,400 to 3,149,824 bytes. It omits allocator
effects, live inflate buffers, temporary matches, KReflate, stack spills,
nested coding and concurrent work. `declared` is the stock header's per-block
decode figure. None of these is RSS or a physical peak measurement.

## Full caller controls

The [six pinned public PDFs](evidence/public.csv) total 483,865 bytes at
−3, 472,949 at −U and **286,438 at both stock −Ue and fit**. Individual
archives are identical to stock −Ue. Five files entered the forward pass.
The 15,713-byte settings fixture missed the file-size gate. In these actual
routes 30 setting searches and 86 trials remained, also with zero hits.
The DCT fixture replaced two of three JPEG offers and the smooth DCT fixture
zero of one. The font fixture used two font layouts and one reconstruction.
The other-encoders fixture had three reconstructions, two Type 1 transforms
and two LZW replacements. The strategies fixture rebuilt 16 of 20 Flate
streams covering 360,259 bytes. Those capabilities are already in main.

[Thread controls](evidence/threads.csv) repeat the page, BA and AC at
T4 and T10, with identical SHA-256 to the corresponding T1 complete frames.
Requested threads do not guarantee that the library schedules that many
workers for these sizes.

## Why exact settings alone are incomplete

A mid-stream Z_SYNC_FLUSH in the second attachment payload defeats every
single-setting match. In [this separate ablation](evidence/proof.csv) on a
scanner wrapper the exact-only fit variant spends an extra search, keeps
1,305 stored bytes and ties stock at 16,384 bytes. Reserve reaches 437 by
falling back to KReflate, but needs another pass.

The sixth policy, `proved`, extends fit. After exact settings fail the
same terminal checks permit one KReflate analysis, only up to 2 MiB
inflated, with a 256-byte maximum **retained** diff. Analysis itself
can allocate more. Commit only after KReflate proves reconstruction,
consumption and inflated content agree, the diff also fits the allowance
and the whole record fits the existing recipe allocation. Free temporary
outputs on decline. This is the only policy with speculative KReflate on
a blocked stream. It costs additional work and transient memory.

- Proved reaches the same 437-byte frame in one forward scan with a
  34-byte diff and 81,017 stored bytes rebuilt. Declaration rises from
  33,554,432 to 73,182,784 bytes, inverse scratch to 12,444,316 bytes.
  Page, BA and AC keep fit's exact outputs on a separate rerun.
- [A longer flushed stream](evidence/diff_boundary.csv) needs 45 diff
  bytes. At 1,548,387 the candidate executes the analysis, then vetoes
  the swap and retains stock's PDX1 exactly. At 1,548,388 and one byte
  above, coverage increases from 1,305 to 182,716 bytes. The three
  stock-reader checks include both exact and one-short capacities.
- Retain this bounded extension as a development option. It has a smaller
  panel than fit. The public fixtures provide no evidence of benefit from
  either intervention.

[Full-frame repeat cases](evidence/repeats.csv) show why reuse cannot
stand in for the final comparison. All four tied stock −Ue. The 13 flushed
streams still got an ordinary 5,795-byte frame, even with 12 diff hits.
Three-way churn stayed ordinary at 263. Interleaved chose the PDF frame
at 5,865 with six exact and seven diff hits. The synthetic mixed wrapper
chose 166,438 bytes, with three of each kind of hit alongside two JPEG,
two LZW, two font and two Type 1 records. The latter two frames retain
all eight KReflate records apiece. Saving encoder analyses does nothing
to remove those records from the decode path.

[ASan and UBSan](evidence/sanitized.csv) passed ten direct overlay cases
with recorded output hashes, including four swaps and two attempted
declines. These include the failed sync setting and a valid reconstruction
one byte over budget. The unchanged archive and separate stock reader
used normal builds. Leak detection was disabled. This covers the
modified translation unit on that subset only.

## Settings, declines and caps

[Input settings](evidence/settings.csv) vary the second stream's zlib
encoder, with Kolmo held at −Ue for the comparison. A level-1 stream
changes 56,202 to 399 bytes, level 9 changes 16,523 to 400. Z_FIXED
increases the input size enough to fit both streams immediately and ties
at 1,714. The reversed one-page attachment input ties at 707. Replacing
its two attachments with A and C changes 31,110 to 792 and increases
the declaration to 94,906,304 bytes. These share the original content.

The [negative wrappers](evidence/declines.csv) all tied stock. ASCII and
unsupported dictionary labels kept the full caller out of the forward
pass. The malformed Adler trailer left only one successful inflation.
The filter array, mixed dictionary and indirect length blocked displacement.
Each ended with an ordinary frame. These are synthetic scanner tests,
including intentionally inconsistent dictionaries.

[Lower memory caps](evidence/caps.csv) demonstrate a separate failure.
At the 256 MiB ultra floor, there is no room for the route's own buffers
beside the minimum nested coding. Even after the swap the page and AC
tie at 17,845 and 30,727, wasting an extra setting search. A 260 MiB
limit lets the page return the same 708-byte frame as at 512 MiB. The
policy sees only the layout allowance. Passing the caller's admission
headroom into a future version could remove this wasted attempt.

## Scope of the recorded runs

The initial encoder on detached local development commit `6324bb1b` generated anchors, threads, public,
layouts and attachment evidence using the first five policies. The
separate sixth policy on local `11ed852b` (integrated at `d34ab6ae`) adds the bounded reconstruction
branch only when explicitly selected. This second encoder generated
proof, diff boundary, repeat, settings, cap, decline and sanitizer rows.
It repeated the page, BA and AC fit comparisons and matched the earlier
hashes. The sanitizer subset compares against the earlier layout hashes
where applicable. The replay script uses this final encoder for all
policies. The recorded batches were run separately, with 150 full-frame
checks and 16 further full-frame ablation checks including duplicates.
[The verifier](check.py) passed across those batches. The consolidated
replay uses a fresh main archive plus the final overlay for every policy.
The [coordination ledger](https://github.com/adnaneben/kolmo/issues/57)
records the integration check separately from these original batches.

## Reproduction and limits

From the integration root with the pinned commit available locally, the
system C11 compiler, Python with zlib 1.2.12 and Poppler pdfinfo/pdfdetach,
run outside controlled measurements. Use fresh private scratch. On Darwin
the test binaries and Python launchers require background QoS. Run under
the shared guard and serialize with any other local development work.

```sh
g=research/native59/phase4cdef/guard.py
python3 -B "$g" sh -ec 'w=$(mktemp -d /tmp/p4g-pdf-XXXXXXXX)
  sh research/native59/phase4g/pdf/replay.sh "$w"'
```

[Build](build.sh) extracts pinned source, Makefile and experimental.mk in
scratch. Stock and [probe](driver.c) link the same unmodified static
archive. Only the probe supplies a private copy of the PDF translation
unit with instrumentation, activating the encoder policies via the forward
entry point. The stock program does all cross-reads separately. The local
arm64 archive digest on the initial build was
`0ef06961c73aef2fd587513ff2c79e0a0994b1f520d04028ed2d96da641fe6e5`.
Toolchain and archive metadata can vary. The derived encoder retains the
pinned source's attribution and licensing. No external encoder is linked.
Python zlib only creates test streams.

[Generator](suite.py) imports the previous explicit six-blob fixture list,
synthetic diagnostics and page builder. Generated inputs use fixed
arithmetic, SHAKE-256 or combinations of those fixtures. The only on-disk
PDF input to each test is its scratch copy. [Cross-check](check.py)
verifies the CSVs, including prior SHA-256s and thread consistency.
The replay script compares each regenerated CSV. Other zlib versions may
change exact bytes, so pinned fixture checks fail closed.

This is a narrow, single-host development experiment. No production change,
holdout evaluation, timing, independent confirmation, allocation fault
injection, concurrent outer calls or qualification. Ordinary fallback and
the historical negatives remain part of the decision. Broader allocation
needs evidence of real displacement frequency and cost, including misses on
mixed, large and indirect streams. Cache admission needs evidence of exact
repetition and comparison cost. Retain these prototypes in research only.
