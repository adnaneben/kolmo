# Phase 4 experiment record

14 December 2026, Riyadh. All new execution here was for correctness, allocation, operation counts or compressed size. Claude's previous window supplies the only native timings in these tables.

## Order of work

1. Read #57, the release and independence requirements, frozen Phase 3 and Claude's §48–51 results. [Claimed the six work areas](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7689405988) before implementation. Kept main, the original clone, prior windows and the controller untouched.
2. Reconstructed 188 comparisons from the 1,584 original rows with [baseline.py](baseline.py). For the T1 adaptive encoder the text size gaps were +1.0–1.4%, binary +1.9–2.8% and tar +9.5–57.3%. See [the performance record](PERFORMANCE.md) for the speed gaps and flags.
3. Developed separate transform, entropy, hardware and qualification branches. Ran the four SQLite and four GIF trials separately on post-#151 main. Retained their [individual dispositions](https://github.com/adnaneben/kolmo/issues/57#issuecomment-7689628453), including unsuccessful trials.
4. Integrated disjoint entropy slots, a bounded scratch fallback, the new transform paths and header-inclusive integrity. Froze the sparse arm, then isolated the copy matcher, then the diffuse entropy choice. Finally priced the optional two-attempt mode with the extra frame allocation. [Protocol](protocol.md) and [negative results](REGRESSIONS.md) describe the controls and exposed inputs.
5. Cross-checked the selected frame hashes, repeated large relocation and partial-crew checks, and prepared the [queue packages](queue/README.md). No new window was started. A separate reviewer is needed before any integration into production.

## Local evidence

| Scope | Result | Limits |
|---|---|---|
| [Forward](sort/README.md) | 29,721 oracle and 3,609 differential checks in each of optimised and ASan/UBSan builds | Serial induction. No measured speedup |
| [Inverse](inverse/checks.tsv) | 109,824 exhaustive comparisons per candidate, large T16 case and cross-build comparisons passed | Pair variant remains a stage experiment |
| [Entropy and filtering](model/README.md) | Compared direct, lagged, interleaved, KRange and copy policies. [Blind retry](model/fallback/README.md) rejected | Individual model trials and integrated N4 have different controls |
| [SIMD](hardware/README.md) | Queue, model and 204 frame comparisons per tested path. NEON, translated SSE2 and scalar agreed | AVX2 and AVX-512BW compiled only |
| [Prior review findings](qualification/README.md) | Bounded KSA, #149 harness 1,330 passes, 400 altered streams, three skipped slots, integrity and guarded relocation | Independent local review. Claude review outstanding |
| Integrated pipeline | 4,844 trials at aba23782, mode mask 15f and fingerprint 3d4ae6f1. Earlier optimised and scalar sanitised trials agreed. Guarded control fingerprint 3826659b | Fingerprints are regression checks |
| Thread and CRC checks | Six partial-crew cases passed TSan at aba23782, digest bcd1c385. [Independent checks](qualification/n4-contract.txt) also covered default and scalar CRC | Actual crew of two, requested 16 |
| Native and scalar fixtures | Seven families × T1/2/4/8/10/16. 42 cases per pass plus 384 altered header checks. Four exchange files shared SHA-256 dd2d72432efb044e5109c7dee516db44dd703b7976c436fbcd24a4525dc8c821. Final arm64 and translated x86 readers accepted opposite peers | Rosetta on the same Mac. Hosted and physical x86 remain open |
| [Final arena rows](evidence/finalarena.tsv) | Plain and sampled each recovered 128 MiB with exact scratch, refused short buffers and relocated 117,374,976 retained literals | One fixture using the automatic encoder |
| [Two attempts](compete.c) | ASan/UBSan, 45 exact-capacity, refusal and restore trials with backing allocations cut to each limit. All 60 actual frame hashes matched the shorter candidate with guarded ties | Small capacity suite and exposed size panels |
| [BZip2 helper](qualification/INVENTORY.md) | 1,040 rotations and 72 complete encoded streams agreed | Full codec 58 routing, cap and timing tests pending |

The [maximum-size two-attempt test](evidence/comparearena.tsv) passed at 128 MiB and rejected each one-byte-short arena. The encoder reserved 853,540,888 bytes. The process high-water mark was 1,123,794,944 bytes with the test buffers touched. The decoder measurement inherits this peak. Relocation is marked NA for this variant because the final scratch can belong to a different attempt than the winning frame.

A second local reviewer checked the selection code and all 60 measured choices. Sparse produced 12 shorter frames, guarded 10, and 38 pairs were byte-identical. Those ties cannot distinguish the preference by observation. The reviewer noted the first capacity test had a larger backing buffer than the declared output capacity. Separate exact allocations now put the ASan boundary at the declared limit.

## Reproduce

From this directory the following checks do no timed work. Use a Mac with the original local git objects and review data for the source comparison. The first two commands need only the checkout.

```sh
python3 verify.py
python3 ../phase3/validation/verify.py
export REVIEW="$HOME/Kolmo-Reviews/review-20261119T083610Z.J62kQD"
python3 baseline.py "$REVIEW" | cmp - evidence/window1.tsv
```

Only during an idle period, one command at a time, with the exclusive log monitored. Keep new results in a fresh directory. Run the archived builds specified in the [manifest](queue/README.md) for the size replay.

```sh
set -eu
export QUEUE_LOG="$REVIEW/evidence/quiet-window.log"
out=$(mktemp -d)
idle_check() { python3 qualification/idle.py "$@"; }
idle_check ./build.sh "$out/test" test.c
idle_check "$out/test"
idle_check ./build.sh "$out/caps" compete.c -O1 -g -fsanitize=address,undefined
idle_check "$out/caps"
idle_check ./build.sh "$out/crew" qualification/n4-contract.c -I../../../src -O1 -g -fsanitize=thread
idle_check "$out/crew"
idle_check ./check.sh "$out/arm"
P4_FLAGS="-O3 -ffp-contract=off -arch x86_64" idle_check ./check.sh "$out/x86" "$out/arm"
idle_check ./check.sh "$out/arm2" "$out/x86"
sh qualification/n4-arena.sh aba23782 > "$out/arena.tsv"
sh qualification/n4-arena.sh aba23782 compare > "$out/comparearena.tsv"
for pair in window1b=integrated control1b=control guarded=guarded compare=compete
do
    f=${pair#*=}.tsv
    idle_check python3 replay.py "../../../../native59-phase4-${pair%=*}" > "$out/$f"
    cmp "$out/$f" "evidence/$f"
    python3 compare.py "$out/$f"
done
```

Do not compare process RSS as an exact fixture. Interpreter and external wrapper versions may affect the three contextual size columns. Keep all discrepancies. No new sealed holdout has been opened.

## Memory planner check

Run `sh qualification/admission.sh | cmp - evidence/admission.csv` while idle. This uses the actual declaration functions from main at 8e2d1502 in a temporary header. UBSan passed 297 schedules and nine invalid or zero-limit checks. The [planner design](DESIGN.md) explains the uncharged overhead. The additional tests and planner do not change the frozen binaries.
