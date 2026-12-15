# Automatic routes and complete-frame comparisons

From the repository root, on the authorized development host, run one guarded command at a time.

```sh
python3 -B research/native59/phase4cdef/guard.py python3 -B research/native59/phase4i/d/test_dashboard.py
python3 -B research/native59/phase4cdef/guard.py python3 -B research/native59/phase4i/d/dashboard.py MANIFEST.jsonl OBS.jsonl OUTDIR
```

Open `OUTDIR/index.html` offline. All records are embedded. The larger reports need a browser with gzip stream support. Select a codec or route to see the associated records and a cell to open the original plan and observation. The two CSV files remain usable without JavaScript.

- `cells.csv` starts from every manifest condition, including missing observations. Status, file size class, effective workers where observed, evidence counts, original line numbers and planner results are retained. One row represents one input under one condition. Thread and level repetitions do not increase the independent family count.
- `routes.csv` groups valid evidence by system, split, mode, path and device. Codec rows and codec/flag rows are **two views of the same bytes**. Only the top-level blocks in each view own raw bytes. Each share divides those bytes by the total raw bytes of valid cells in the group. Graph leaves and nested references are counts only. One trial call is one attempt, including a zero-size decline. A trace may include repeated probes and non-final calls. A missing call, fallback cause, route label or comparison remains unknown. Explicit bypass evidence can be supplied separately from calls.
- The producer must independently parse the frame, verify clean and diagnostic parity and check every reader and hash before it supplies a successful row. The dashboard checks the joins and recorded consistency. It cannot recover bytes from digests or authenticate an unverified producer. The edge exercise uses [the stock harness](../lab.py).
- `alternatives` is restricted to valid, eligible complete archives with identical input, effective options and constraints. The reported diagnostic is automatic bytes minus the smallest of automatic and measured alternative bytes. Relative regret divides by that minimum. A positive difference identifies a costly size decision, without attributing the full difference to each selected block. Multiple winning alternatives can tie. A file with no alternative has unknown regret. The displayed coverage denominator includes only demonstrated eligible inputs, once each per condition, and their raw bytes. A trial payload or a failure to decode cannot substitute for an alternative. Unobserved eligibility, untested services, probe costs, peak memory and speed remain open. No diagnostic becomes a routing rule.

## Where to look in the pinned implementations

[M](https://github.com/adnaneben/kolmo/tree/8e2d15029a09eebb9060f473a774c944774304c8) and
[R](https://github.com/adnaneben/kolmo/tree/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a) are separate products. These are source predictions until exercised.

| Route | Decision and evidence |
| --- | --- |
| KIMG 31 | Ordinary level 8 maps to MAX sublevel 1, so it misses the default-level trial. At 9 and U, check an 8-bit header, file size at least 128 KiB, over 64 KiB of block pixels, row phase and a strict win against the rival including its metadata or storage. [M levels](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/api/api.c#L232), [M geometry](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/compress.c#L1179-L1198), [M trial](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/blocks.c#L910-L923), [R levels](https://github.com/adnaneben/kolmo/blob/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a/src/api/api.c#L213), [R geometry](https://github.com/adnaneben/kolmo/blob/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a/src/core/compress.c#L201-L219), [R trial](https://github.com/adnaneben/kolmo/blob/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a/src/core/blocks.c#L629-L641). |
| Image graph, CMI and 16-bit samples | Codec 12 can use a predictor graph and BWT leaves. Ultra may try the plain image model 17 against a graph. The separate IMG16 transform uses flag 6. Identify the actual block and children. [Graph and CMI](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/blocks.c#L559-L595), [IMG16](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/blocks.c#L427-L429). |
| XML, HTML, SVG and textual SQL | [Text-kind labels are research-only](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/kolmo.c#L62-L65). Shared JSON, table, log and line trials can precede a word dictionary. The [M word gate](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/plan/planner.c#L530-L545) and [R gate](https://github.com/adnaneben/kolmo/blob/ab747ee3a732ebac64b02edee31eacd9cd9f2f2a/src/plan/planner.c#L521-L536) require at least 65,536 bytes and probe at most 2 MiB. At least 5% high bytes tightens the default threshold from strictly below 99% to strictly below 85%. A proposed dictionary can be skipped or dropped. Inspect [actual flag 9](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/blocks.c#L438-L443) and [the subsequent overrides](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/blocks.c#L640-L670). |
| SQLite 53 | M rebuild at Ultra uses [the binary database or WAL checks](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/transforms/sqlite.c#L376-L400), including 512–65,536 byte power-of-two pages and separate WAL framing. The database check rejects reserved bytes. [The wrapper](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/compress.c#L144-L206) runs the ordinary path first, requires the layout probe at most 230/256 of the original probe, reserves held memory, and bounds the nested frame to beat the ordinary result and raw bytes strictly. A declined route retains the ordinary path. Keep SQL statements, binary database, WAL and inert padded records separate. |

The [4H historical table](../../phase4h/evidence/cases.csv) shows gray as GRAPH/t0 at 65,551 bytes with a +598-byte loss, RGB16 as KLZMA/t1, XML as BWT18/t1 at 59,407 bytes and synthetic padded dbpages as GRAPH/t0 with a +4,823-byte loss. None qualifies KIMG, IMG16, a word trial above threshold or a SQLite route.

## Generated boundary exercise

[edge.py](edge.py) contains the complete deterministic recipes, seeds and group order. All controls are new synthetic development data under the repository licence. Regenerate in a fresh directory with `edge.py plan OUT`, then `edge.py NAME OUT LIB` for each name in the emitted order and `edge.py verify OUT`, each using the guarded invocation above with the lab's pinned libraries. No command downloads data. Hold each related set together. Count related PGM variants as one family, PPM as one, XML as one and SQL as one. Cases are deliberately thin.

The PGM file threshold varies only comment length, with a 511 × 256 raster. The pixel threshold holds file size constant at 128 KiB and changes geometry. A single complete raster of exactly 65,537 bytes is impossible because the length is prime and the [header check](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/plan/meta.c#L202) requires a stride of at least two and four or more rows. The nearest larger legal control has 198 × 331 pixels. Multi-block nonzero phase remains open. PPM compares flat and correlated RGB samples. XML has Arabic and a namespace, while SQL includes DDL, escaped apostrophes and NULL. Whitespace varies their exact lengths by one byte around the 64 KiB gate. A missing dictionary flag alone cannot establish why the dictionary was absent.

## Stock observations on exposed inputs

The [112 planned conditions](edge-plan.jsonl) produced [112 successful archives](edge-obs.jsonl). Each clean frame matched its diagnostic build byte for byte and restored the original bytes through M, R and R0. The 56 paired M and R archive hashes matched. On both pins, the level 9 PGM at threshold, correlated PPM, XML and SQL threshold cases had identical archive hashes for T1, T4 and T10. Every job recorded one worker taking a top-level block. This is a single-block result. It gives no evidence of speedup or total activity inside a codec.

Per pin, the 28 image conditions contain 14 KIMG bypasses and 14 actual KIMG trials. Eight trials won and six lost. No zero-size KIMG decline was observed. The eight winners account for 1,080,513 of 5,568,896 valid input-condition bytes across that pin's full 56-cell edge panel (19.40%). This share includes thread repetitions and has no workload interpretation.

| Generated input | Level 8 frame | Level 9 frame | Ultra frame | KIMG trial payload at 9 and U |
| --- | ---: | ---: | ---: | ---: |
| PGM 131,071 B | GRAPH 63,516 | GRAPH 63,516 | CMI 61,756 | Bypassed |
| PGM 131,072 B | GRAPH 63,516 | KIMG 62,892 | CMI 61,756 | 62,840 |
| PGM 131,073 B | GRAPH 63,517 | KIMG 62,893 | CMI 61,756 | 62,841 |
| PGM 65,535 pixels | BWT 32,160 | BWT 32,160 | CM 31,058 | Bypassed |
| PGM 65,536 pixels | BWT 32,164 | BWT 32,164 | CM 31,034 | Bypassed |
| PGM 65,538 pixels | BWT 32,644 | KLZMA 33,511 | CM 31,308 | 96,790 |
| PPM correlated | KLZMA 70,827 | KIMG 44,445 | KIMG 44,445 | 44,393 |
| PPM flat | BWT 160 | BWT 160 | BWT 160 | 152 |

Values are complete T1 archive bytes for both M and R except for the separately identified trial column. All level 8 image jobs bypassed KIMG. On flat RGB the 152-byte KIMG trial loses against a 108-byte BWT payload even though the latter occupies 160 bytes after the common 52-byte overhead. A trial alone is ineligible for a complete-archive regret calculation. The 65,538-pixel high-comment case shows a pre-existing inversion of **+867 B** from level 8 to 9. Ultra ties level 9 on both PPMs and level 8 ties 9 on several controls. These observations do not establish any improvement from a new codec.

At 65,535 / 65,536 / 65,537 bytes, XML took KLZH2 flag 1 at level 5 (6,308 B each), BWT flag 0 at levels 8 and 9 (3,384 / 3,352 / 3,356 B) and CM flag 0 at Ultra (2,141 B each). SQL took flag 2 at every level, with KLZH2 (8,267 B each), BWT (4,810 / 4,778 / 4,782 B) and CM (3,634 B each) respectively. No automatic frame used flag 9. The trace does not record every planner branch, so the exact dictionary proposal or cancellation remains unknown.

## Forced dictionary diagnostics

[The separate probe](word.py) ran only the six exposed text controls under M and R, using the pinned clean libraries. Reproduce with `word.py LIB OUTFILE` under the same guard. Each [diagnostic record](word.jsonl) retains the input digest, raw return code, and where accepted, the transformed length, dictionary metadata, both coded stream lengths and hashes and the restored hashes. The two pins agreed on the following byte counts.

| Input | Raw KLZH2 probe | KLZH2 with word dictionary | Threshold | Difference including 4-byte length |
| --- | ---: | ---: | ---: | ---: |
| XML 65,535 B | — | Declined before probe | — | — |
| XML 65,536 B | 8,035 | 5,422 | <85% | −2,609 |
| XML 65,537 B | 8,035 | 5,422 | <85% | −2,609 |
| SQL 65,535 B | — | Declined before probe | — | — |
| SQL 65,536 B | 11,339 | 8,446 | <99% | −2,889 |
| SQL 65,537 B | 11,340 | 8,446 | <99% | −2,890 |

The [word encoder](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/transforms/word.c#L28-L46) returned −1 on the four below-threshold controls. All eight accepted transforms and the corresponding plain and transformed KLZH2 streams restored exactly with M, R and R0. At threshold the XML contained 18,336 high bytes and three dictionary entries containing non-ASCII bytes. SQL had zero of both. We applied the [level 3 size probe](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/common.h#L42-L52) to the full inputs, all shorter than its 2 MiB planning window. All eight accepted transforms cleared their respective size bars. The last column charges the transformed-length field in addition to the in-stream dictionary. It omits the common frame and does not enter the planner comparison. In particular, both automatic level 9 archives at threshold were smaller than these forced payloads. Testing a change to the planner would require logging the preceding transform decisions and comparing complete archives under identical constraints.
