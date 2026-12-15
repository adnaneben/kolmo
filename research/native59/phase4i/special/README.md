# PDF rebuild admission

Research only. [Protocol](DESIGN.md) and [generator](cases.py) frozen at `f602dcd2` before evaluating any files. This tests one way to reduce the encoder work of the [Phase 4G proved policy](../../phase4g/pdf/README.md). The normal and sync-flushed variants share two synthetic attachments. Repeat caps and requested thread counts are controls on the same inputs. These cannot explain the historical 93 misses, identify prevalence, or qualify a shipping change. Keep #146 after 0.0.3.

## Decision

Retain census reuse for independent review. Retain the budget screen as a research option with an explicit caveat about provisional coverage. All 17 complete frames from each new arm matched 4G proved byte for byte. Across 16 ordinary configurations the instrumented first-fit arm matched main −Ue. The fault configuration used the corresponding ample main references. [All 99 archives](evidence/frames.csv) passed the separate stock reader and negative checks. The denominator includes multiple policies, thread requests and caps on identical input.

| Totals over 17 configurations per arm | 4G proved | Census reuse | Reuse and budget |
|---|---:|---:|---:|
| Extra dictionary censuses | 13 | 0 | 0 |
| Setting searches / individual trials | 30 / 37 | 30 / 37 | 27 / 33 |
| KReflate analyses | 7 | 7 | 6 |
| Speculative KReflate allocation requests | 728 | 728 | 607 |
| Sum of those requests, bytes | 69,873,456 | 69,873,456 | 58,229,414 |
| Swaps before the caller checks | 12 | 12 | 8 |
| Provisional stored coverage, bytes | 995,679 | 995,679 | 695,755 |
| Stored coverage in selected PDF frames, bytes | 685,907 | 685,907 | 685,907 |

Each arm still performs 33 successful inflations totaling 39,606,005 bytes. No case lost coverage or replacement count against original first fit. The original census remains mandatory. No observed veto used the intermediate minimum-diff gate. Its distinct branch needs a targeted future check.

## Measured effects

At 512 MiB and T1 the integrated PDF frames are smaller than the ordinary ones **because of the previous 4G swap**. The new changes save no further bytes. All sizes below include headers, plans, checksums and nested data. The declared decode requirement is in bytes for one block. It is distinct from the encoder cap.

| Page | Main −U | Main −Ue | 4G proved | Census only | Census and budget | Main → PDF declaration | Inverse scratch |
|---|---:|---:|---:|---:|---:|---:|---:|
| Normal | 2,050 | 2,050 | 1,440 | 1,440 | 1,440 | 33,554,432 → 79,806,400 | 2,097,152 |
| Sync flush | 2,101 | 2,101 | 1,477 | 1,477 | 1,477 | 33,554,432 → 94,906,304 | 18,014,704 |

The first exact record replaces 1,231 bytes of stored fill. Both inputs also hold a 1,151,699-byte log. Its stored size is 76,211 bytes, or 76,213 with sync flush. Each stream alone fits. Both together exceed the normal layout allowance. Stock keeps the fill and misses the one-eighth coverage gate, returning an ordinary CM frame. Phase 4G permits replacing that first record with the log when it proves a byte-exact recipe. The second record needs either a zlib setting or a 34-byte reconstruction diff. Each win has a single nested CM block and requires more work from the stock reader to regenerate the log. All three swap policies pay the same two inflations, totaling 2,397,512 bytes.

The caller needs room for the input, the full PDX1, 2 MiB of scratch and the 256 MiB ultra floor. For these two cases the exact thresholds are 271,764,921 and 271,764,955 bytes, respectively. The PDX1 lengths in the roomy cases are 1,153,908 and 1,153,940 bytes. This is one necessary admission test. Other comparison and decode gates still apply.

| Case | What the budget check does | Result versus 4G proved |
|---|---|---|
| Both pages at 256 MiB | Skip the second setting search. On the flushed stream also skip speculative reconstruction | Same ordinary archives. The flushed case avoids 121 requests for 11,644,042 bytes in total, largest 2,097,152 |
| Normal, threshold −1 | Minimum record cost is exact, skip the second setting search | Same 2,050-byte ordinary frame |
| Flushed, threshold −1 | Minimum cost fits, full analysis proves the record misses by one byte | Same 2,101-byte ordinary frame, all 121 requests still incurred |

In those four cases the budget variant does lose **provisional** 4G coverage. It keeps the same 1,231 stored bytes as first fit. The larger speculative coverage was rejected before nested coding, so no PDF record survived into any of the four archives in either arm. Census reuse alone retains that speculative coverage too.

Both the exact threshold and one byte above returned the same PDF frames as the 512 MiB cases. T4 at 512 MiB matched T1 across all six arms on both pages. These are requested worker counts. The nested frame has only one block.

- Reversing the attachments lets main −Ue keep the log immediately. It already achieves 1,444 bytes versus 2,047 at −U. All overlays tie that result.
- Damaged Adler, a single-filter array and a harmless trailing comment containing a stream marker stay ordinary at 2,050, 2,054 and 2,071 bytes respectively. The latter two show missed opportunities on pages whose attachments Poppler extracts successfully.
- Injecting refusal of the first speculative KReflate allocation on the flushed page caused all three affected arms to keep the first 1,231 stored bytes. Each made two requests totaling 9,204 bytes, with one refused. Each returned the same 2,101-byte ordinary frame as main. This single failure does not cover arbitrary allocation sites.

## Mechanism and bounds

[The private caller](overlay.py) passes its census and the available PDX1 allowance into a generated copy of the Phase 4G forward pass. No edit to main, the caller's final gates, the wire format or the decoder. The same main export supplies a separately linked stock tool. Arms `first`, `proved`, `reuse` and `admit` share the instrumented binary. Their baseline policies are unmodified first fit and the prior bounded reconstruction branch. The other two use the caller's census, with only `admit` checking the allowance. All arms count prospective lengths when they reach a swap check. These measurements cannot estimate the net cost of adding this arithmetic to uninstrumented code.

- Reusing `streams` and `flate` is exact here. In pinned `kolmo_pdfd_census` the JPEG callback affects only the division between two DCT counters. It cannot change either reused field, the input span, or the traversal. The caller's original census remains. Every conservative 4G eligibility check, including the terminal suffix check, still runs.
- [The test](admit.h) applies only after 4G identifies a terminal candidate for displacement, with no later stream, transformed font, other kept record, or trial callback. The new body length is `n - used + un`. It includes the whole original file except the replaced stored bytes. The only recipe record has gap `q` from byte zero. Add both unsigned varints for gap and content length, one kind byte, the parameter bytes, the one-byte record count, the encoded recipe length and four magic bytes. Stored parameters need at least two bytes and are possible only if the first compressed block has the prefix tested by main. An ordinary zlib setting needs three. A successful wrapped KReflate diff contains at least two header bytes and a flag, plus its length field.
- A lower bound above the remaining allowance rules out a swap before search. After a setting miss the minimum diff rule can rule out reconstruction separately. Recheck the actual `record_len` before resetting either writer. On decline, ordinary cleanup frees any temporary diff while the first record’s recipe and body remain intact. Whenever the swap commits, the driver checks the predicted size against the real PDX1. This argument relies on the pinned terminal policy and is unsafe to generalize to streams followed by other replacements.
- [Request counting](requests.h) covers only malloc, calloc and realloc reached in the speculative KReflate analysis, including its internal proof. It counts the full requested size on growth or refusal. These sums omit caller and nested buffers, ordinary work, allocator effects, stack and resident memory. The separate `writer_capacity` field is the end-of-pass sum of recipe, body and output capacities. `work_charge` is the encoder's setting charge. No timing, scaling, physical peak or independent qualification. The diagnostic state is for one encode per process. It is unsuitable for concurrent outer calls.

## Checks and replay

[Every row](evidence/frames.csv) describes an actual whole-file encode. `ultra` and `stock` are the untouched library without and with rebuild. `stored` counts kept Flate bytes before the caller's final decision. `selected` counts only the stored bytes represented in the final PDF frame. Empty instrument columns mean unavailable. `pre_search`, `pre_diff` and `post_proof` distinguish where a speculative swap was vetoed. `requests`, `request_bytes`, `largest` and `refused` apply to the one scoped KReflate request counter. `budget` is the maximum PDX1 length under the caller test, floored at zero. `minimum` and `proposed` are zero when the policy never reaches those steps.

[Generation and verification](verify.py) use Poppler for page counts and extraction of both attachments except on the intentional checksum corruption. The Phase 4H control parser accounts for outer and nested frames. [Stock reader](frame.c) checks the exact declaration and exact destination length, byte equality, sentinels, refusals one byte below each limit, a one-byte truncation and a corrupted header CRC. No stock input is a saved fixture. [Input hashes](evidence/inputs.csv) disambiguate the pages.

For an offline consistency check with matching zlib run `python3 -B research/native59/phase4i/special/check.py` under the shared guard. For full replay outside controlled measurements, serialize access to the Mac and run from the checkout root in an empty private directory, for example on Darwin

```sh
w=$(mktemp -d /tmp/kolmo-4i-pdf-XXXXXXXX)
python3 -B research/native59/phase4cdef/guard.py /usr/bin/taskpolicy -b \
    sh research/native59/phase4i/special/replay.sh "$w"
```

[Replay](replay.sh) uses the Phase 4H A library export helper for pinned main. It needs that Git object locally, a C compiler, make, Python and Poppler. The recorded run reused a read-only export of that commit with stock library SHA-256 `c05d9ee0b56e7b07754fc4b0917f801e500fc34f981810481e59102753c6cc2c` on arm64 Darwin, Apple clang 21, Python 3.9.6, zlib 1.2.12 and Poppler 26.11.0. A different zlib can change the generated bytes. Build artifacts and job outputs stay in private scratch. [Build](build.sh) and per-configuration `verify.py` calls ran separately under the shared guard, with selected jobs split into `controls`, `proved`, `reuse` and `admit` steps. Each C process checks Darwin background QoS. The generated translation units retain the pinned source notices.
