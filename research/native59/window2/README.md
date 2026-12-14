# Window 2 • Single-threaded KSA and KBWT comparison

Claude controls the Mac queue, reference preparation, inputs, load limits,
timeouts, run order, repetitions and result collection. This directory supplies
a candidate executable and a one-cell launcher. It does not submit jobs.

## Frozen package

On the Mac, run `research/native59/window2/build.sh` from the repository root.
It requires a **new** output directory and defaults to `../native59-window2`.
Pass another path to reproduce the build without replacing an existing package.
The script builds with the reference optimisation flags, freezes the binary hash
in the package's copy of `cell.sh`, and checks both native copies using untimed
forward and inverse calls. It also requires rejection of an incorrect primary.
The source template cannot start a native cell until the digest is filled in.

Check the handoff digest of `SHA256SUMS` independently before use. Verify
`shasum -a 256 -c SHA256SUMS` from the package and
`shasum -a 256 -c ../native59-window2/source.sha256` from the repository.
`build.txt` records the checkout at compilation and the compiler command.
The source manifest identifies the exact driver and algorithm inputs even
when the driver was staged for review after compilation.

## One cell

The queue runner calls the **packaged** launcher once per cell, substituting
its own arguments. The runner supplies `BASELINE_BIN` for the reference arms,
pointing to the frozen c89c88f2 baseline's `bin` directory. The launcher checks
the selected pair for equality and checks the executable's SHA-256 before exec.
It passes input paths through unchanged.

```sh
"$package/cell.sh" "$arm" run "$stage" "$prefix" 1 "$raw"
```

- Arms are `ref`, `ref-aa`, `native` and `native-aa`. Reference A/A maps to
  `stage_bench-aa`. Native A/A maps to `stage_bench-native-aa`.
- Stages are `sais_fwd` and `sais_inv`. Only T1 is accepted.
- Use the same reference-prepared `.meta`, `.lzp`, `.bwt` and raw block
  for all arms. The maximum raw block size is 128 MiB. The driver checks
  sizes and primary metadata. The runner owns input identity and pairing.
- Native `check` in place of `run` performs the same validation without
  reading any clocks or printing a results row.
- On success, `run` emits one TSV row with stage, threads, wall seconds,
  CPU seconds, peak RSS bytes, output bytes, restored and note. Treat
  nonzero exit as failure. `na:no-bwt` is a skipped stage.

## Measurement scope and limitations

The native note `native:scalar,no-aux,out-of-place` marks a difference in
work. The reference transforms in place and produces or consumes sampled
rows. Native uses disjoint buffers and only the primary index. The forward
arm builds a complete suffix array using induced sorting, then gathers
the BWT. The inverse arm follows a single cycle. Agreement here covers
the column, primary and restored bytes only. This comparison cannot certify
auxiliary rows, an integrated codec, thread scaling or release performance.

Both arms load the raw block, stage input, expected output and prefilled
destination before timing. The native wall and process CPU interval includes
scratch allocation, transform and free. Peak RSS is the process high water
mark sampled immediately afterwards, before verification. For a stage input
of length n, native forward scratch is 4n plus `ksa_induced_bytes(n)` and
inverse scratch is `kbwt_inverse_bytes(n)`. These exclude stack, allocator
overhead and the preloaded buffers.

Forward verification compares every column byte and the primary index to
the prepared reference, then independently restores and compares the LZP
bytes using native inverse. Inverse verification uses the prepared column
and primary directly and compares every restored LZP byte.
