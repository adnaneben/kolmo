# Reproduction and comparison

Use a clean integration checkout with main 8e2d1502 available in Git. All commands below are untimed. Mac checks require the existing queue log to show no active cells. Do not run during an exclusive window. Linux panel replay requires nice 19. Local reference platform was Apple arm64, Apple Clang 21 and C11 at O3 with contraction disabled.

```sh
set -eu
p=research/native59/phase4cdef
python3 "$p/guard.py" sh "$p/build.sh"
python3 "$p/guard.py" python3 "$p/peers.py" produce build/p4x/peers
cmp build/p4x/peers/frames.csv "$p/evidence/peers.csv"
python3 "$p/guard.py" sh "$p/sanitizers.sh"
python3 "$p/guard.py" nice -n 19 python3 -B "$p/panel.py"
cmp build/p4x/panel.csv "$p/evidence/panel.csv"
cmp build/p4x/frames.csv "$p/evidence/frames.csv"
python3 "$p/guard.py" python3 "$p/large.py" > build/p4x/large.csv
cmp build/p4x/large.csv "$p/evidence/large.csv"
python3 "$p/report.py"
git diff --exit-code -- "$p/evidence"
P4X_BUILD=build/peer python3 "$p/guard.py" sh "$p/build.sh"
sh "$p/portfolio/run.sh" "$PWD"
```

On the original Mac the sandbox declined nice. The Python panel and C workers independently request and verify background QoS. The lower-priority request on the compiler is best effort. On a different compiler, rerun the peer manifests and compare frame digests independently of binary hashes.

## What was compared

A through G follow [the original design](PROTOCOL.md). H uses a second selector fixed after the long-copy failure. It calls policy 4 for high-entropy samples in place of the original unconditional raw bypass. The optional [portfolio](portfolio/README.md) was developed subsequently and runs both encoders afresh. No training, learning database or benchmark filenames enter the codec. The frame table has 328 A–H outputs plus 18 stress oracle rows. All passed decode and full byte comparison. A and F are also fed to the other decoder. The equality assertions use whole bytes, not just lengths.

The 18 historical inputs include exact regenerated source tar bytes and synthetic generators. Fingerprints are checked against pre-existing prices and archive SHA-256s against frozen and external comparisons. For transfer, verify all 20 digests from the 4F split. Only after routing, reuse the six previously verified policy lengths on these 38 inputs, including the real outer header and raw choice. Add the freshly measured B length and raw cost. On stress, recompute all six policies. Charge the selector the entire difference from the smallest eligible frame. No paid search is hidden in G or H.

The 12-fixture peer matrix checks full T1/2/4/8/10/16 re-encodes and reference reads. It repeats exact byte capacity, short capacity, admission boundaries, header, payload and resealed inner mutation checks at T1. Native optimized, ASan+UBSan and TSan manifests match. This matrix exercises select sizes and policies. It does not prove the entire supported domain. The separate [128 MiB test](evidence/large.csv) uses zeros.

[Historical drivers](history/README.md), [external controls](qualification/ANCHORS.md), [architecture workflow](../../../.github/workflows/phase4cdef.yml) and [Claude preflight](measurement/HANDOFF.md) have separate prerequisites.
