# Reusing exact Flate settings within one PDF

**Keep this experiment isolated.** Both cache layouts avoid encoder searches on synthetic documents with exact repetitions. Neither found a repeated setting on any of the six existing PDF test files. No speed, memory high-water mark, archive gain or qualification result follows.

## What changes

The [candidate](cache.h) runs only after the original header, successful inflation, Adler check, minimum-size and layout tests. It has 16 slots, either one slot per index or eight pairs with most-recent first. The length and four zlib trailer bytes pick an index. A hit requires matching compressed and inflated lengths, the same effective settings mask and a **full compressed-byte comparison** against a previous stream at a saved offset in this immutable document. No stream data is retained. Only exact zlib or stored-block settings are cached. Different Flate streams with identical inflated bytes cannot authorize reuse.

The original search is deterministic for a given stream and mask. The entry records the exact unsigned work increment of that successful search. A hit restores that charge, even if later stages reject the stream. Failure, reconstruction, the optional keep test, font handling, record construction and inverse stay on the original path. In particular, an identical zlib stream can occur under different Type 1 dictionaries. Only the preliminary setting is shared. The candidate retains neither owned buffers nor any cross-document state.

Each 48-byte slot uses offsets, lengths, the work increment, a mask and scalar settings. The 768-byte automatic table is zeroed per forward call. Two-way lookup can move one additional 48-byte record through a temporary. Stack frame overhead and compiler spills are unmeasured. Neither variant requests additional heap. The forward scan skips each successfully inflated stream. Summing compared lengths therefore gives an upper bound of one document length for one-way and twice the document length for two-way. It is not an actual count of bus traffic. The test-only trace stores up to 4,096 events separately from the candidate and aborts on overflow. Instrumented builds are for single-worker verification only.

## Untimed results

[Direct mapping](evidence/ways1.csv) · [Two ways](evidence/ways2.csv). All 28 cases per variant agreed with the unchanged main library on every PDX1 byte and public statistic. Each original decoder restored the document at exact capacity and refused a one-byte-short buffer with guards intact. The instrumented reference and variant agreed at every lookup on source position, lengths, match result and exact before/after work. Non-hits also matched trial counts. Hits executed no setting trials. Final layout, waste, total work and callback counts also matched. The optimized and ASan+UBSan overlays gave identical CSVs. The linked main library itself was built normally.

| Case | Original searches | One-way | Two-way | Observation |
|---|---:|---:|---:|---|
| 24 repeated streams | 24 | 1 | 1 | 23 full-byte hits |
| Two alternating contents | 20 | 20 | 2 | The original index conflict caused 19 evictions |
| Two colliding stored streams | 32 | 32 | 2 | Two-way made 61 comparisons with up to 500,383 compared bytes |
| Three colliding stored streams | 30 | 30 | 30 | Both churn. Two-way compared up to 467,571 bytes on a 248,346-byte input |
| 48 unique streams | 48 | 48 | 48 | Two-way spent up to 47,537 comparison bytes with no reuse |
| Eight multi-trial streams | 8 | 1 | 1 | Real setting trials fell from 16 to 2 |
| Six repository PDFs combined | 36 | 36 | 36 | All 96 original trials remained. Two-way added three failed comparisons |

The 22 generated diagnostics totaled 296 searches and 414 setting trials. One-way used 163 and 274, two-way 108 and 219. These totals overweight deliberately repeated inputs. In the work-stop case all paths stopped after stream 76 of 100. The final charge of 80,434,980 exceeded the unchanged 80,136,696 threshold, checked before the next stream. A hit discount would change which records are considered. The exact layout bound admitted two replacements and one byte less admitted one. Identical compressed bytes under alternating font declarations yielded three Type 1 records across six copies. No failed settings were memoized.

## Provenance and replay

[Generator](cases.py) builds 22 PDF-like scanner inputs from deterministic SHAKE-256 bytes, simple patterns and Python zlib 1.2.12. Collisions use equal-length stored streams and adjacent byte differences summing to zero with zero first moment, preserving Adler-32. The other six inputs are only the test PDFs already tracked under tests/pdfflate at 8e2d15029a09eebb9060f473a774c944774304c8. They are read by explicit blob path. No personal files, directory discovery or held-out data enter this experiment. The CSVs pin each input and layout by SHA-256. The gate is normally 1,024 bytes as in the main PDF route. Borrowed JPEG and font callbacks are absent. This checks the transform, not end-to-end level selection.

[Instrumentation](instrument.py) verifies pdfflate.c and its header against pinned main and SHA-256. It requires unique source anchors, creates a private symbol-renamed translation unit under build/pdf-repeat and leaves production unchanged. No external compression implementation is linked into the candidate. The original main source and its licence and attribution requirements still apply. The static reference archive used here had SHA-256 `bf2ca9739b9172ea5e9b1b956ad8bb603853283cb7b5c71c626e6ab2ecccda88`. Archive metadata may vary on rebuild.

From the repository root with pinned main available, use a fresh scratch location and run outside controlled measurements. A pre-existing matching archive can replace the first two build steps. The Mac denied the nice request here. Each test process independently required Darwin background QoS and the guard monitored the exclusive queue.

```sh
set -eu
p=research/native59/phase4cdef
c=$p/pdf-repeat
w=build/pdf-repeat
mkdir -p "$w/main"
git archive 8e2d15029a09eebb9060f473a774c944774304c8 src Makefile experimental.mk | tar xf - -C "$w/main"
python3 -B "$p/guard.py" nice -n 19 make -C "$w/main" -j1 build/libkolmo.a
python3 -B "$p/guard.py" nice -n 19 sh "$c/suite.sh" "$w/main/build/libkolmo.a"
cmp "$w/ways1.csv" "$c/evidence/ways1.csv"
cmp "$w/ways2.csv" "$c/evidence/ways2.csv"
```

A later independent study should first establish how frequently exact compressed repetitions occur, with separate costs for unique inputs and conflict-heavy inputs. The current evidence does not justify changing the main encoder.
