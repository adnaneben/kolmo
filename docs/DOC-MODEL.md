# Document contexts for context mixing (draft)

Status: draft, not in a release. Sizes only; no timing was measured. Code: `src/codecs/cm_doc.h`, hooks in
`src/codecs/cm.c`. Research scripts and the harness: `research/doc-content-model/`.

## What it is

Codec 7 model 4 gains an optional lexer of PDF and PostScript syntax (context mask bit 0). The encoder sets it at `-U`
only, for content its detector takes for a document (`cm_doc_detect`); every other stream is coded as before, byte for
byte. `SPEC.md`, "Model 4, document contexts", describes the stream.

## Inputs

PDFs of `$V/pdf/corpus/dev` (29) and `holdout` (7), each rewritten by `research/doc-content-model/extract.py`: every
Flate stream that inflates is replaced by its inflated bytes, image and other binary stream payloads are removed, the
rest stays in file order (the definition of draft PR #124). Dev 22,072,739 bytes, holdout 14,460,154. One thread per
tool. paq8px -8 ran on a fixed subset only: dev `d16_bashref`, `v_group_candidate_brochure`, `WavPack5PortingGuide`,
`wavpack_readme`, `d20_energystar`, `d15_zlib.3`, `d03_UnionpayAutoFill`, `d02_AppleCardLogo`, `d01_PearlIDIcon`
(2,921,210 bytes); holdout: every file but `digital_govt_architecture_2022` (1,083,380 bytes, of which 476,604 are an
incompressible file).

## Which codec handles this content today

`-9` codes it with block sorting (`max: bwt`), never with context mixing: level 9 promises practical decode speed.
`-U` codes it with model 4 (text contexts when four 16 KiB slices are 95% text, else the binary contexts). Nothing in
this change touches level 9, and its output is unchanged on both sets.

## Results (bytes)

| set | kolmo -9 | xz -9e | kolmo -U before | kolmo -U after | paq8px -8 |
|---|---|---|---|---|---|
| dev, 29 files | 4,984,506 | 5,064,336 | 4,079,018 | 3,988,275 (-2.2%) | not run |
| dev, paq subset | 695,025 | 727,840 | 585,984 | 572,110 (-2.4%) | 476,468 |
| holdout, 7 files | 1,950,553 | 1,996,760 | 1,621,639 | 1,480,999 (-8.7%) | not run |
| holdout, paq subset | 644,342 | 644,232 | 623,895 | 617,974 (-0.9%) | 590,627 |

`-U` after is still 20% larger than paq8px -8 on the dev subset and 4.6% larger on the holdout subset. The goal of
reaching paq8px is not met.

Per file at `-U`, the change runs from -13.5% (`digital_govt_architecture_2022`) and -7.5%
(`forward_reverse_supply_info_mgmt`) to +3.8% (35 bytes, `d09_ik-disclosure-closed`). Six files under 4 KB grow by 1.5
to 3.8% (four dev, two holdout; 18 to 35 bytes each), `d15_zlib.3` grows 0.4%, and `algorithmic_patterns`, 93% a binary
colour table, grows 0.4%. Four small dev files are unchanged.

## Each idea (harness: model 4 alone, no planner)

Content set: 11 dev streams, 5,702,541 bytes (page content of seven PDFs, two small whole files, a dictionary part, an
object stream), text contexts as the baseline.

| step, stacked | bytes | against baseline |
|---|---|---|
| text contexts (baseline) | 509,047 | |
| lexer: string-only words, contexts 25-29, mixer class | 482,173 | -5.3% |
| + "same token as last time" flag | 481,067 | -5.5% |
| + context 30: extrapolated number, order-6 string | 478,884 | -5.9% |
| + context 31 | 478,464 | -6.0% |
| + binary regime (binary contexts in 25-31 by byte class) | 474,171 | -6.9% |

Fonts (`v_group_candidate_brochure`, 908,544 bytes of sfnt programs; binary contexts 195,493): following the sfnt
tables with their record lengths 196,905 -> 195,928 (-0.5%); the 16-bit table contexts 191,989 (-2.0% more).

paq8px -8 on single parts, for scale: page content of `d16_bashref` 97,382 (ours 110,148), of `hold_bash` 81,227
(93,294); the `GPOS` tables of one PDF 58,029 (84,633 before the font contexts), `glyf` 43,365 (54,612), `GSUB` 7,016
(12,681). The gap is widest on 16-bit font tables.

## What did not work

- A numeric transform of page content (each operand as its difference from the same operand of the previous use of the
  operator): larger on all seven content streams tried, +3% to +39% at `-9` and +5% to +55% under model 4. Restricted
  to the operators that take absolute positions (`Tm re m l c v y cm`), nine streams: at `-9` three are smaller (-6.1%,
  -0.8%, -0.2%) and six larger (+0.1% to +7.7%); under model 4 two are smaller (-0.7%, -0.03%) and seven larger. The
  extrapolated-number context does this job at `-U`.
- Font tables as integer columns, at `-9`, over the dev fonts: `loca` as differences 21,488 -> 15,969 (5.5 KB of 2.3 MB
  of coded fonts); `hmtx` as two difference columns 46,029 -> 59,535, worse. `glyf` (1,185,724 at `-9`, half the coded
  font bytes) was not transformed.
- Table size: four times the lines gains 1.2 to 2.4% on two files; a memory trade, left alone.

## Found and not built

- Type 1 fonts: undoing the eexec and charstring encryption takes the 15 font programs of `d16_bashref` from 107,515 to
  50,149 at `-U` and from 108,764 to 56,247 at `-9` (paq8px -8 on the stored bytes: 106,799). With it that file would be
  near 167 KB at `-U` against paq8px's 209,116. It needs the stream's `Length1`/`Length2`, which the PDF container
  route has; prototype in `research/doc-content-model/t1proto.py`.
- Small PDFs share boilerplate and colour profiles: `d01_PearlIDIcon` costs 3,765 bytes alone and about 1,100 after two
  similar files in the same stream. A built-in priming text would capture that; the format has no dictionary today.
- A planner misfire outside this change: `-U` on the concatenated font programs of `v_group_candidate_brochure` gives
  275,792 bytes with the default analysis and 195,545 with `--analysis none`.

## Acceptance checks

- Size ledger (`benchmark/ledger/ledger.py`): no size changes in 580 entries. Determinism check: 152 frames, OK.
- Existing frames decode: no existing header value changes meaning; mask bit 0 was refused before.
- Encode cost, from instruction counts on one 1.3 MB file at `-U -T1`: 26.71 G -> 28.23 G (+5.7%); peak memory +0.9 MB.
  Timing is still needed, for encode and decode, before this can leave draft.
- Still to do before leaving draft: the normative text in `FORMAT.md` and the Python reference decoder
  (`tests/cm_reference.py`) for the lexer.
- PDF files as stored (streams still deflated) are outside the committed corpora. Ten dev PDFs at `-U`: seven
  unchanged, three take the document contexts and grow by 51 to 116 bytes (4,201,408 -> 4,201,628 in total, +0.005%).
