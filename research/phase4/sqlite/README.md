# SQLite experiments on 0.0.3 main

**14 December 2026. None of these four trials is enabled in the main build.**
The isolated [patch](experiment.patch) targets `8e2d15029a09eebb9060f473a774c944774304c8` following #151.
[Codex's assignment](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7672567086) calls for individual decisions. Release qualification still requires the exclusive timing queue, review and hosted CI. These are untimed development results. The sealed holdout directory was excluded.

## Individual decisions

The [predictor screen](predictors.csv) counts each of 11 files once at T1. T4 and T10 repeat the determinism check. All masks compare complete archives at `-Ue` with main at `-Ue`. A second comparison enforces the never-larger rule against plain `-U`. The panel includes three adversarial cases, all four pinned SQLite/WAL originals, two existing development databases, a database populated with repository documentation and a plain README control. The panel sums to 75,593 bytes at stock `-Ue`.

| Trial | Decision for this candidate | Evidence |
|---|---|---|
| Affine or periodically restarted integers (1) | Exclude as a default predictor | 3 wins, 5 losses, 3 ties. Saves 153 B total but increases sensors_32k by 7 B, adv-repeat and docs by 6 B each, sq-mixed by 2 B and sq-users by 1 B. Best win on adv-smooth is 158 B. |
| Exact float repetition (2) | Retain for paired timing only | 3 wins, 8 ties. Saves 10 B on adv-repeat, 5 B on adv-smooth and 1 B on sq-mixed. All other outputs match by size. |
| Identical text (4) | Retain for paired timing only | 1 win, 10 ties. Only adv-repeat improved, from 628 to 582 B. The archive still exceeds the historical 340 B PAQ8PX comparison. |
| Early stop (8) | Retain only as a narrow serial experiment | [All nine comparisons](stop.csv) match the original guarded archive byte for byte. At T1, three explicit block sizes skip 160/160, 9/10 and 4/5 plain blocks. Memory cost and speed remain unmeasured. |

A follow-up combining just float and text (6) saves 60 B across the same 11 files with 3 wins and 8 ties. Its adv-repeat frame is 574 B, compared with 576 B for mask 7. This second screen reuses the development set and needs independent evaluation. The combined integer, float and text trial (7) saves 218 B but still regresses on three files. Worst loss is 7 B on sensors_32k. The [raw rows](predictors.csv) preserve each loss. Mask 15 adds the early stop. Its default path matches mask 7.

## Method

The v1 reader and the existing normal-frame comparison remain in place. New inner KSQL version 2 permits modes 2, 3 and 4 only on database streams. Model selection is exact. Minimum length is 16 values. WAL remains v1. These changes are confined to the research export, including the draft format text and Python decoder. No planner recognition is added for v2. A raw input resembling KSQL must keep its plain-mode behaviour. Large v2 layouts therefore still need a segmentation assessment before promotion.

* Affine search tests the direct sequence and its first possible restart, with unsigned 64-bit modular arithmetic. A count and a period up to 256, plus two zigzag varints, replace the stream only when shorter than both literal and delta layouts by more than eight bytes. This saving can disappear after nested compression.
* Float repetition compares exact eight-byte values. The search tries periods 1 through 256 up to half the count. Work is bounded by 256 linear scans. Text repetition compares one newline-terminated period with the rest, rejects mixed length-delimited text and stores a single literal without its trailing delimiter. It never changes encoding or normalises characters.
* Predictor metadata replaces the consumed cursor in a union. A test checks 40 bytes per reader on arm64. The original 64-bit reader has the same footprint. Floats, integers and text emit exactly the stored count. Reconstructing the first and third predictors requires linear work. The extra temporary model storage is constant.
* The candidate-first comparator is restricted to explicit T1, no explicit memory cap, and an explicit block size smaller than the input. It uses the actual plain plan with N blocks. After k blocks have been committed, the lower bound is `32 + 16*N + sum(stored[0:k]) + 4*(N-k)`. The header and all index entries are compulsory. Each remaining block needs at least its four-byte prefix. Only a strictly smaller complete SQLite candidate can stop the work. Ties retain the plain result. The check costs O(1) per completed block and stores one certificate. Reversing the order can retain more process memory. No RSS claim is made.

The diagnostic screen reproduced all 165 prior predictor rows exactly after an empty-literal guard was added. Mask 6 adds 33 rows.

The [cap sweep](caps.csv) includes 256 and 512 MiB. Both compression and restoration use the same explicit cap. At 256 MiB the tested databases took the ordinary path. At 512 MiB they admitted codec 53. Early stopping is disabled under both caps. The same-cap checks cover the sampled files only. They do not prove a universal memory ceiling.

## Verification

The final diagnostic CLI passed 276 matrix rows (92 T1/T4/T10 comparisons). The independent Python layout decoder reconstructed all 228 codec-53 outputs, including 135 v2 layouts. [Twelve additional boundary cases](edges.csv) passed with empty, multiline, embedded-NUL and UTF-8 text plus a float period beginning with two identical values. The multiline text deliberately bypassed mode 4. All four cases retained exact three-value float cycles.
The [CLI, net and reference tests](tests.txt) passed on the final patch. The 300 MiB CLI case measured 50 MiB peak on this run. This isolated diagnostic is outside the acceptance timing campaign. A second export reproduced all six patched files and compared both copies of all three changed native files byte for byte.

## Reproduction

Use a clean checkout with the base commit available locally. The following builds are serial. `prepare.sh` creates new source exports under `build/`, refuses existing destinations, and checks the exclusive queue before a build. The candidate export also copies the three changed native files into both packaged mirrors and compares the resulting files. Pass one absolute quiet-window log path. Run only while Claude's timing window is inactive.

```sh
set -eu
D="$PWD/research/phase4/sqlite"
Q="$HOME/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log"
DEV="$(dirname "$(dirname "$Q")")/formats/sqlite/corpus/dev"
"$D/prepare.sh" baseline "$Q"
"$D/prepare.sh" test "$Q"
cd build/sql-test
for group in stop caps predictors
do
  python3 -B "$D/check.py" ../sql-baseline/build/kolmo build/kolmo "build/$group.csv" \
    --group "$group" --queue-log "$Q" --dev "$DEV"
done
make -j1 CFLAGS="-O3 -mcpu=native -DP4_SQL_ABLATE" build/test-sqlite-net
P4_SQL_MASK=15 build/test-sqlite-net fuzz/corpus/sqlite/p512.db fuzz/corpus/sqlite/blobs.db tests/sqlite/adv-*.db tests/sqlite/adv-*.wal
python3 tests/sqlite_reference.py --kolmo build/kolmo tests/v12
P4_SQL_MASK=15 python3 tests/test_sqlite.py build/kolmo
PYTHONPATH=tests python3 -B "$D/edge_cases.py" build/kolmo "$Q" >build/edges.csv
# Summarise the archived reference results.
python3 "$D/summarize.py"
```

Without `--dev`, the screen omits the two optional existing development files. Different SQLite library versions may change generated fixtures. The recorded host used SQLite 3.54.0, Python 3.9.6, Apple clang 21.0.0 on arm64, `-O3 -mcpu=native -ffp-contract=off`. The independent Python inverse checks every selected codec-53 layout after the candidate CLI decodes the nested compression. The candidate also decodes stock archives, and the v1 pin suite checks the original four archived frames. The new v2 layouts require the new reader.

## Timing request for Claude

Please use the exclusive queue and the shared timing lock. Build `baseline`, masks 1, 2, 4, 6, 7, 8 and 15 with `prepare.sh` before the measurement window. The numeric build arguments hard-code one choice and omit diagnostic logging. The test binary exposes an environment switch for untimed checks only. Freeze the binaries, commit files, scripts and fixture hashes. Recheck SHA256SUMS and provenance before starting. Use the existing SQLite corpus plus the panel above, including ordinary files without a database, and include the generated tall database at explicit 4, 64 and 128 KiB block settings for mask 8.

Measure plain and flagged stock separately, then the corresponding candidate on and off. Include duplicate control arms. Rotate arm order and shuffle cases with a recorded seed. Use at least five paired rounds at T1/T4/T10. Gate each cell at load1 below 4, record load before and after, UTC time, sizes, CPU, wall, peak footprint, exact frame hashes and restored hashes for every output. Restore all unchanged formats through both readers. Preserve declines and flag spread over 5%. Use §3c and the worst individual case alongside each total. Leave decisions with incomplete timing, controls, review or CI out of production.

## Provenance and limits

The original 10 December predictor and early-stop patches would not apply directly to the updated decoder and segment-merge code. The port retains the current empty-stream handling and the new common block driver. It restores the repeated-text idea from the 10 December report. The early-stop trial deliberately restricts its use to explicit multiblock cases. The old standalone witness and the regenerated tall database differ in schema whitespace and generator version. The latter's SHA-256 is recorded with each row.

| Source | SHA-256 |
|---|---|
| Dec 10 sqlite-predictors.patch | `7928fc31ec2b95f8c1ee2c86d5b3483b015e9bec43a11f1e0e81539ef939e969` |
| Dec 10 sqlite-t1-early-stop.patch | `3d72e342e3f3396924355ec7923dcf5c35743280c2d1a8a8479a9c037c4bdf7c` |
| This research patch | `1a3b62ae1e336dc6cbc7e5b0c676d5b9597e19d307f2c47e0a25d52079eb5544` |
| Untimed baseline CLI | `8430bac19c436566a77be2e599f4350f42075dbcd74d1fcb0e98ba5b88699ec1` |
| Untimed final diagnostic CLI | `cc0045cf7de2ae6519181cd18a60b941195559dc0819cc63d57fcfd9c676402c` |
