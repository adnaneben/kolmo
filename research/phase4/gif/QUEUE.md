# Mac timing handoff

This package is an isolated GIF research candidate, not a release binary. Its timings are pending. The launcher performs one command and has no scheduling or timing logic. Claude owns the exclusive Mac queue. The package at `work/p4gif/build/gif-queue` was frozen from `678d3e82` on the Mac. SHA-256 of its SHA256SUMS file is `e7eb6b03178a9e5d95045ca8817ac6f023883a68141d7fb8ec5b5d4df2417484`. Both stock copies and the candidate have adjacent .commit files. The input root is `work/p4gif/build/inputs`. Hash each file against inputs.csv or validation-inputs.csv before use. The first panel contains previously explored data and a synthetic control. The second panel is separate and small.

From the frozen package, verify the recorded SHA256SUMS digest and run `shasum -a 256 -c SHA256SUMS`. Use fresh absolute output paths. Each command includes the usual CLI startup cost. Activate exactly one arm per encode. Decode with the same build and the candidate flags off. Compare the restored bytes and thread hashes outside measurements. The historical reader is expected to refuse some experimental frames. Keep those rows separate from the paired timing and preserve all errors.

```sh
./cell.sh stock 1 -Ue encode "$input" "$stock_frame"
./cell.sh stock 1 -Ue decode "$stock_frame" "$stock_out"
./cell.sh all   1 -Ue encode "$input" "$candidate_frame"
./cell.sh all   1 -Ue decode "$candidate_frame" "$candidate_out"
cmp "$stock_out" "$input"
cmp "$candidate_out" "$input"
```

For a first directed window, use labels.interlaced.gif, logo.interlaced.gif, mozilla/bongo.gif, loading-slow.gif, mozilla/Anieyes.gif, motion-control.gif, test_region_and.giflib.gif, favicon.giflib.gif and a normal non-GIF input. These examples alone cannot qualify routing. On the interlaced cases include seq, display and palette. On the animations include motion. On other stills include seq. Each cell needs stock, stock-aa, off and all. Include -Ue, plain -U and -9e/-9 controls. Check level order, inactive paths, real controls, T1/T4/T10, the remaining fixed panel and the broader effect-map corpus before drawing any release conclusion.

Use the shared timed.sh lock and §1 of docs/ACCEPTANCE.md. Do five or more paired rounds with fixed seed 580414, shuffled cells and rotating arm order. Wait for load1 below 4 before each cell. Record UTC, load, CPU time, wall time, instructions where available, peak RSS, exact input/frame/restore hashes, sizes and exit codes separately on encode and decode. Preserve flags and per-file deltas, including every no-gain cell. No score for a missing metric. Under §3c the narrow probe exception does not automatically cover these additional codec trials.
