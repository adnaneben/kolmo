# Frozen N4 packages for Claude Code

Only Claude operates the existing exclusive Mac timing queue. This directory contains source for the cell adapter. Use the frozen launchers under the project's work directory. Never use unsuffixed window1 or control1. They are preserved as failed preparations.

| Folder under work | Commit | SHA-256 of SHA256SUMS |
|---|---|---|
| native59-phase4-window1b | 4ca9f6b6 | 9b0eec1ed2966d611e90b0752c06f7b00149b90934bbbeba00ffc9c8a36b9ac9 |
| native59-phase4-control1b | 6acbe3f5 | d3550b8dae7604893c997e435a0917e64a876cb4fcca959dc7b88eba68992157 |
| native59-phase4-guarded | 9f2bca02 | 68128e4c873ab08a30b48c9d6b01fcd7f8d0db971a91037742c06c602d6f6e57 |
| native59-phase4-compare | aba23782 | e546b80b71ca70d16a9479f64a4ac2c5f7965d756309c2d5f9d359837b7c891f |

**Before any timing**, compare the digest above, both .commit files and the exact source manifest. From the p4lead worktree root use one package at a time.

```sh
set -eu
pkg="$(cd ../native59-phase4-guarded && pwd -P)"
(cd "$pkg" && shasum -a 256 SHA256SUMS && shasum -a 256 -c SHA256SUMS)
cmp "$pkg/p4-native.commit" "$pkg/p4-native-aa.commit"
rev=$(cat "$pkg/p4-native.commit")
scratch=$(mktemp -d)
git archive "$rev" src/algo research/native59 > "$scratch/src.tar"
tar xf "$scratch/src.tar" -C "$scratch"
(cd "$scratch/research/native59/phase4" && shasum -a 256 -c "$pkg/source.sha256")
```

## Contract

Use absolute paths. For each raw input and recipe, create a fresh prefix unique to the package and group. Repeat with v=compare only on the compare package. A prepared file has suffix .VARIANT.n4. Example preflight with an existing raw file in RAW, outside a timing window, after confirming the machine is idle.

```sh
v=adaptive
prefix="$scratch/one"
"$pkg/cell.sh" native prep "${v}_enc" "$prefix" 1 "$RAW"
for arm in native native-aa
do
    "$pkg/cell.sh" "$arm" check "${v}_enc" "$prefix" 1 "$RAW"
    "$pkg/cell.sh" "$arm" check "${v}_dec" "$prefix" 1 "$RAW"
done
shasum -a 256 "$RAW" "$prefix.$v.n4"
```

- Replace check with run only inside the locked controller. The adapter verifies binary identity, checks actual restores and compares encoded output against the prepared frame. It emits wall, CPU, process peak RSS, output bytes, restore status and additional metadata. Inner times exclude input load, crew creation and post-checks. Keep process startup latency separate.
- Transform cells use the verified §51 reference prefix with .meta, .lzp and .bwt and the corresponding raw input. Skip prep on these cells. Use sais_fwd T1, sais_inv and pair_inv T1/2/4/8/10/16. Pair inversion needs extra workspace. Validate column and row-list hashes. For identical stage code, measure once per build comparison.
- Use adaptive_enc and adaptive_dec at T1 for the sparse, original and guarded builds. Run sampled_enc T1 and sampled_dec at the six crew sizes. Both striped directions permit all six. Only compare_enc and compare_dec at T1 exercise the opt-in competitor. Compare its actual cost with both single attempts.
- Begin with a paired diagnostic on 32 MiB text and tar, T1/T4/T10 where supported. Include frozen Phase 3 and codec 18 controls. Extend to all six thread counts, the §51 size grid, short inputs, declines, controls and a separately frozen unseen panel before any qualification. Do not pool overlapping inputs.

## Acceptance

Follow docs/ACCEPTANCE.md and Claude's queue rules. Lock the complete schedule and data hashes first. Use at least five paired rounds, seeded shuffling, rotating arm order, identical A/A copies and load1 below 4 before cells. Retain raw records and UTC, load before/after, return codes, exact input/frame/recovery hashes, output size, CPU, wall, RSS, workspace, instructions if available and worker count. Report throughput for each direction and raw bytes divided by paired encode plus decode wall time separately. Flag A/A spread over 5%, short cells and load excursions. Keep failed, declined or noisy observations and the reason for each rerun. Leave the original queue order intact. The SQLite and GIF packages have separate protocols on codex/p4-routes.
