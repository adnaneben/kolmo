# Complete-file references on the exposed Phase 4B panel

All 180 outputs restored the exact input, including SHA-256 verification. Both Kolmo CLIs also read each other's 18 frames. Pinned main and the installed 0.0.2 release produced identical hashes on 17 inputs. On `code.x86`, main used 334,439 B and the release used 334,679 B. [Inputs](anchors/inputs.tsv) · [Versions, binary digests and commands](anchors/tools.tsv) · [All 180 frame sizes and digests](anchors/frames.tsv)

These are complete emitted files in bytes with their respective headers, including expansion. The Phase 4B codec 18 comparator prices a bare codec payload or raw on decline. Its policy 4 file column includes the research envelope and omits the production wrapper and planner. Keep those three measurements distinct.

| Encoder | Eight synthetic | Nine repository | Source archive | Largest increase vs main, B | File |
| --- | ---: | ---: | ---: | ---: | --- |
| Kolmo main -9 | 1,911,956 | 1,171,303 | 722,882 | 0 | reference |
| Kolmo 0.0.2 -9 | 1,911,956 | 1,171,543 | 722,882 | 240 | code.x86 |
| gzip -9 | 2,916,735 | 2,587,830 | 998,332 | 643,523 | lzp |
| xz -9e | 2,070,944 | 1,558,232 | 760,860 | 152,749 | code.x86 |
| bzip2 -9 | 2,401,079 | 1,836,472 | 836,854 | 421,724 | mixed.bin |
| zstd -19 | 2,165,554 | 1,702,884 | 786,282 | 169,653 | binary |
| lz4 -1 | 3,801,645 | 3,821,719 | 1,621,456 | 1,096,099 | mixed.bin |
| brotli -q 11 | 2,135,525 | 1,572,837 | 758,687 | 145,627 | gray-big.pgm |
| bsc default | 2,135,856 | 1,367,052 | 731,860 | 187,566 | binary |
| bzip3 default | 2,082,206 | 1,323,222 | 724,790 | 179,107 | binary |

The synthetic total hides seven main losses in eight cases against the smallest selected external file. Main lost 8,021 B on skew, 4,310 B on text and 885 B on runs to bzip3. It lost 1,212 B on lzp, 144 B on period, 118 B on zero and 44 B on random to brotli. On binary it beat the nearest external result, xz, by 75,226 B. It was smaller than every selected external output on the nine repository inputs and the source archive. This is a per-file comparison of fixed settings on exposed data. No speed, ranking across settings or holdout result follows.

## Reproduce

Inputs use the eight named `tests/independence/inputs.c` recipes, nine tracked blobs and the exact `git archive --format=tar` of `src` at main `8e2d15029a09eebb9060f473a774c944774304c8`. All 18 lengths and project FNV fingerprints match [the original table](../../phase4b/evidence/final.csv) before any comparisons run. The archiver was Apple Git 2.54.0 (Apple Git-157), the compiler Apple clang 21.0.0 (clang-2100.4.1.1) and the host macOS arm64. The locally installed Homebrew formula names v0.0.2. Both CLIs print version 0.0.2, so use the binary SHA-256 values to distinguish them.

Run from repository root with only one job, outside the exclusive queue. The seven external CLI names plus bzip3, and Homebrew `kolmo` 0.0.2, must be on PATH. The CLI configurations fix one worker where configurable. The local bsc 3.4.0 links only libc++ and libSystem, without OpenMP. The runner also sets `OMP_NUM_THREADS=1` and `OMP_THREAD_LIMIT=1`. The commands use identical neutral filenames. Gzip omits timestamps and original names. Every decoder checks the complete file. The script checks the Mac queue before each command and during long calls. The initial metadata probe treated a binary tail after a version line as text and stopped before encoding. The corrected run reads just the first line.

```sh
set -eu
q=research/native59/phase4cdef/qualification
base=8e2d15029a09eebb9060f473a774c944774304c8
d=$(mktemp -d)
git archive "$base" Makefile experimental.mk VERSION src tests/independence | tar -xf - -C "$d"
nice -n 19 make -C "$d" -j1 ARCH= build/kolmo
nice -n 19 python3 -B tests/check_release_docs.py "$d/build/kolmo"
nice -n 19 python3 -B "$q/anchors.py" --main "$d/build/kolmo" --folder "$d/anchors"
for f in inputs tools frames; do cmp "$q/anchors/$f.tsv" "$d/anchors/$f.tsv"; done
nice -n 19 python3 -B "$q/recovery.py" "$d/build/kolmo" > "$d/recovery.tsv"
cmp "$q/recovery.tsv" "$d/recovery.tsv"
```

Use `python3 -B anchors.py` from this folder for a metadata consistency check and panel totals without running codecs. The reproduction comparison expects the same binary fingerprints. A different compiler or platform may generate different executable hashes. The [fixture recovery check](recovery.tsv) deliberately requires the two recorded CLI hashes. Preserve a new build's results separately if they differ.
