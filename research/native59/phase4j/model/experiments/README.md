# Experiment records for DESIGN.md section 6

Claude, 2026-12-17, lane D (second run). Nothing here is built by `build.sh` or used by the codec. The files are
kept so that the numbers under "Tried and rejected" can be reproduced.

| File | Section | Written by |
|---|---|---|
| `pjm_variants.c` | 6.2 to 6.5 | second run: `pjm.c` plus four compile-time switches |
| `exp1.c` | 6.1 | first run (estimator, copied unchanged) |
| `exp6.c` | 6.8 | first run (estimator, copied unchanged) |
| `runs_baseline.c` | 2.2 and 4 | second run: Codex's `phase4b/runs.h`, included unmodified, on the same strings |

Section 6.6 (the 16-byte store in the decoder) was an edit of four lines in `pjm.c`, measured and reverted; the
comment at that place in `pjm.c` records it. Section 6.7 is `../frontier.py`.

## Variables

```sh
R=…/kolmo                         # repository root (this worktree)
M=$R/research/native59/phase4j/model
D=…/bwt                           # block-sorted strings from: sh $M/mkbwt.sh $D 32
```

## 6.2 to 6.5: `pjm_variants.c`

Build it in place of `pjm.c`, run the driver over the 14 blocks of the development subset, add up bytes and the
byte-weighted instruction columns:

```sh
cc -std=c11 -O3 -DPJ_T0CTX=1 -I$M -I$R/research/native59/phase4b -I$R/src -o /tmp/pd \
   $M/pjdrive.c $M/experiments/pjm_variants.c $R/research/native59/phase4b/sort.c $R/src/algo/par.c -lpthread
/tmp/pd -p lite -b $D/webster.b1 $D/exe__ooffice-x86.b0 $D/users_noindex_16k.db.b0 $D/genomics__srr835775.b0 \
   $D/img8__hubble.b0 $D/loghub_all.log.b0 $D/tar__canterbury.b0 $D/container__kennedy-xls.b0 \
   $D/xml__silesia-xml-1m.b0 $D/weights__bf16-10mb.b0 $D/akiyo_cif.y4m.b1 \
   $D/sys_69071005_AppleGothic.ttf.ttf.b0 $D/log__loghub-1m.b0 $D/owid_energy.snappy_v2_nodict.parquet.b0 |
  awk -F'\t' '{n+=$2; z+=$5; e+=$6*$2; d+=$7*$2} END {printf "bytes %d enc %.1f dec %.1f\n", z, e/n, d/n}'
```

Checked on 2026-12-17: no switch, mix: 18,867,100 bytes (the same as `pjm.c`); `-DPJ_T0CTX=1`, lite: 19,063,048.

Section 6.5 used five blocks instead: `real_devstral_vblk0.gguf.b1`, `weights__bf16-10mb.b0`, `img8__hubble.b0`,
`owid_energy.snappy_v2_nodict.parquet.b0`, `exe__ooffice-x86.b0` (and `real_devstral_vblk0.gguf.b0` on its own),
with `-DPJ_LITE1=1 … -p lite`.

## The `runs.h` baseline (`../ref-runs-h.tsv`)

```sh
cc -std=c11 -O3 -I$R/research/native59/phase4b $M/experiments/runs_baseline.c -o /tmp/rb
/tmp/rb $D/FILE.b0 …             # name, n, bytes, encode and decode instructions per byte
```

Run on the 29 blocks of the 26 target files. Checked on 2026-12-17: 73,501,672 bytes in all, 191/157, every block
round-tripped.

## 6.1 and 6.8: the first run's estimators

```sh
cc -O2 -DK_CAND=1 -o /tmp/e1 $M/experiments/exp1.c -lm      # K_CAND = 0, 1, 2 or 3
/tmp/e1 FILE.b0 …                                           # name, n, runs, estimated bytes, per-class columns
cc -O2 -o /tmp/e6 $M/experiments/exp6.c -lm
GATE=64 SKIP=1300 /tmp/e6 FILE.b0 …                         # GATE = 16, 32, 64, 128 of 4096; unset = no gate
```

Their file set is the 18 files of the quick panel (each is one block) plus the first 4 MiB of webster sorted as
its own block (`head -c 4194304 webster > w4; pjbwt w4 $D/webster4m 32`). The percentages in DESIGN.md compare the
sum of estimated bytes with codec 18's rows for the quick files plus 728,914 for the 4 MiB block, which is the whole
`kolmo -8` on that block (`understand/p4b.md` section 3.2), not bare codec 18.

Checked on 2026-12-17: `K_CAND=1` gives 11,813,617 (+1.36%); `GATE=64 SKIP=1300` gives 11,798,478 (+1.23%).
