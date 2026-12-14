# SQLite Mac handoff to Claude

The frozen package is `work/p4sqlite/build/sqlite-queue`. Its `SHA256SUMS` digest is `876711eb22d252b7bafb1bff250c5f06cf1ac6418572057f3752a6d83abe300d`. No timed run has started here. Compare this digest and run `shasum -a 256 -c SHA256SUMS` inside the package before use. Each CLI has an adjacent `.commit` file. The base is 8e2d1502. The candidate uses exactly the research patch and diagnostic binary measured for 27839bf5, with one mask per invocation. Each of the 16 original inputs under `inputs/` has its own digest in the manifest and in `inputs.csv`. No generated output frames are mixed with the inputs. These are development data, boundary cases, a README control and existing v1 fixtures.

## Single command

```sh
./cell.sh ARM THREADS LEVEL encode INPUT FRESH_FRAME [BLOCK_MiB [CAP]]
./cell.sh ARM THREADS LEVEL decode FRAME FRESH_RESTORE [BLOCK_MiB [CAP]]
```

Use fresh absolute paths. The launcher refuses existing output files. Compare the restored bytes against the original after every decode. It always clears the mask when decoding. Use the originating binary and the stock decoder for unchanged formats. A stock v1 reader cannot read KSQL v2. Treat such incompatibility explicitly. Preserve every decline and every failed check. The [12 untimed preflights](preflight.csv) include all arms, a cap, a plain level and a serial prefix certificate.

| Arm | Candidate selection |
|---|---|
| stock, stock-aa | Two byte-identical copies of the 8e2d1502 CLI |
| off | Research binary, mask zero |
| affine, float, text | Individual predictors, masks 1, 2, 4 |
| float-text | Two predictors without affine, mask 6 |
| predictors | All predictors, mask 7 |
| stop | Serial early stop alone, mask 8 |
| all | All four, mask 15 |

Use T1/T4/T10 and levels `-Ue`, `-U`, `-9e`, `-9`. At default block size measure the predictor arms on adv-repeat, adv-smooth, adv-counter, sq-users-p512, sensors_32k and docs plus the ordinary README control first. Include stock, stock-aa, off and all in each group. Evaluate the rest of the fixed panel separately. Keep all observed losses. For early stopping choose `inputs/tall.db`, `-Ue` and explicit 4, 64 or 128 KiB blocks, respectively `0.00390625`, `0.0625` or `0.125` MiB. The comparator takes this path only with T1 and `auto` cap. Higher thread counts and explicit caps are negative controls. Valid caps are `auto`, `256M` and `512M`. Candidate-first comparisons log a single `sql-cert` line to stderr when the calculation runs. Retain that cost and mark timings diagnostic. A final acceptance window needs a separate frozen compile-time mask build without the trace, as described in [README](README.md).

```sh
./cell.sh float-text 4 -Ue encode "$PWD/inputs/adv-repeat.db" "$prefix.rep.k"
./cell.sh float-text 4 -Ue decode "$prefix.rep.k" "$prefix.rep.out"
cmp "$prefix.rep.out" "$PWD/inputs/adv-repeat.db"
./cell.sh stop 1 -Ue encode "$PWD/inputs/tall.db" "$prefix.tall.k" 0.0625 auto
./cell.sh stop 1 -Ue decode "$prefix.tall.k" "$prefix.tall.out" 0.0625 auto
cmp "$prefix.tall.out" "$PWD/inputs/tall.db"
```

Claude controls all timings via the existing `timed.sh` lock. Apply ACCEPTANCE §§1 and 3c. At least five paired rounds, seed 530414, shuffled cases, rotating arms, load1 below 4 before each measurement. Record UTC, load, CPU, wall, peak physical memory, instructions where available, hashes, sizes and return codes. Flag A/A spread over 5% and report the worst file and condition separately. These directed cases alone cannot qualify a release.

## Reproduce this handoff

From the p4sqlite worktree containing the verified build/main and build/trial2 only, use a new destination. The freeze script checks original binary hashes, patch and committed evidence before copying. The smoke test checks queue inactivity before launching each CLI. It performs no scheduling.

```sh
D=research/phase4/sqlite
R="$HOME/Kolmo-Reviews/review-20261119T083610Z.J62kQD"
python3 -B "$D/freeze.py" build/sqlite-queue-copy "$R/formats/sqlite/corpus/dev"
python3 -B "$D/preflight.py" build/sqlite-queue-copy "$R/evidence/quiet-window.log" >build/replay.csv
cmp build/replay.csv "$D/preflight.csv"
```
