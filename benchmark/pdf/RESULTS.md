# PDF route (`-Ue`, PR #125): results

Sizes come from `benchmark/pdf/sweep.py` and the timing runs of the review workspace (`$V/pdf/perf`, verdict s35);
decode memory from the release gate below. Machine: the M5 (Apple silicon), one process at a time.

## Sizes: raw and guarded totals

`sweep.py` runs the research build with the whole-file guard off (`KOLMO_PDF_NOGUARD`), so each row is the raw PDF
frame. The library never writes a PDF frame larger than the ordinary one (core/compress.c compares them), so the total
that stands for the route is the **guarded** one: per file, the smaller of the PDF frame and the ordinary frame.
Before 2026-12-13 the report summed the raw trials only (Codex, issue #57): on `gate-sweep2.tsv`, dev at `-U` with
arm `1024nf`, raw 20,276,573 B against guarded 20,276,101 B (d04_play-button-arrow.pdf: 5,388 B raw, 4,916 B
ordinary). The report now prints both, and `sweep.py selftest` (run by `make check`) checks the accounting on a
mixed win/loss table.

Third sweep (`gate-sweep3.tsv`, arm `1024nfg`: the kinds and lane gates the library ships, every file forced through
the route, the guard off):

| split | level | files | main bytes | raw bytes | raw | guarded bytes | guarded | losers |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| dev | -5 | 29 | 31,667,988 | 28,327,612 | -10.55% | 28,326,945 | -10.55% | 2 |
| dev | -9 | 29 | 30,770,486 | 26,174,889 | -14.94% | 26,174,505 | -14.94% | 2 |
| dev | -U | 29 | 30,439,381 | 21,236,324 | -30.23% | 21,235,852 | -30.24% | 1 |
| holdout (native PDFs) | -U | 6 | 11,489,622 | 8,348,778 | -27.34% | 8,348,778 | -27.34% | 0 |
| holdout-wrapper (control) | -U | 1 | 476,656 | 476,656 | 0 | 476,656 | 0 | 0 |

**Wrapper control.** `d18_cups_letter.pdf` (476,604 bytes, SHA-256 `3c880b40...14ffe7b`) is a gzip file (magic
`1f 8b`) around a PDF 1.7: the route never sees `%PDF-`, so it measures the ordinary fallback. It stays in the holdout
as a labelled control and is no longer counted with the PDFs. With the shipped gates (census, 64 KiB, the share
tests), `-Ue` against `-U`: dev 30,439,381 to 21,930,406 B (-27.95%, 13 of 29 routed); holdout, 6 native PDFs,
11,489,622 to 8,448,685 B (-26.47%, 4 routed); the control unchanged. (The figure published before, 7 holdout files
11,966,278 to 8,925,341 B, -25.41%, counted the control.)

## Decode memory, threads and `-M`

Accepted for 0.0.3 as it is (owner, 2026-12-13); lowering it is
[issue #146](https://github.com/adnaneben/kolmo/issues/146). A PDF frame declares the working set of one worker (one
nested block, the layout, the output, the largest stream's rebuild). With more threads the decoder runs more nested
blocks and stream rebuilds at once, as far as its limit allows; without `-M` the limit is `auto` (half of RAM). Under
`-M` at or above the declared figure it stays within the limit; below it, the frame is refused before any output
(exit 1, `kolmo: needs N to decode (limit M)`; `KOLMO_ERR_MEMORY` in the library).

**Correctness of the gate** (local, 2026-12-13, the PR head's build; frames written at `-Ue -T4`, decoded by the
same binary; peak RSS from `/usr/bin/time -l`, a single run, not a timing): every decode at `-M 256M`, `512M`, `1G`
and none, at T1, T4 and T10, gave the file back (SHA-256) with peak RSS under the limit. No worst-case file needs
more than 256 MiB, so none is refused at these limits; below each frame's figure every one is refused cleanly at T1
and T10 (exit 1, the message, no output file).

| file (size) | declared | peak RSS MiB at T1 / T4 / T10: -M 256M | -M 512M | -M 1G | no -M |
|---|---:|---|---|---|---|
| forward_reverse_supply_info_mgmt (4.5 MB) | 152 MiB | 145 / 234 / 239 | 145 / 422 / 490 | 145 / 457 / 929 | 145 / 423 / 942 |
| algorithmic_patterns (3.2 MB) | 197 MiB | 109 / 223 / 229 | 109 / 372 / 427 | 109 / 357 / 531 | 109 / 354 / 530 |
| reigate_english_2019 (1.9 MB) | 128 MiB | 92 / 195 / 196 | 92 / 194 / 198 | 92 / 195 / 198 | 92 / 195 / 198 |
| arabic_public_book (16.1 MB) | 70 MiB | 64 / 122 / 122 | 64 / 121 / 166 | 64 / 121 / 185 | 64 / 119 / 189 |

**Measured figures** (peak RSS and decode time against main's `-U` frame, three rounds, under the timing lock): queue
id `pdf-mem-gate` in `$V/evidence/QUIET_WINDOW_QUEUE.txt`; rows in `$V/formats/pdf/rows/pdf-mem-gate.jsonl`. They
are not in this file until that run has been judged.
