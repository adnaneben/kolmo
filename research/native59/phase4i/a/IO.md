# Stock I/O controls

[Plan](io-plan.json) · [Sources](io_probe.py) · [Runner](io_run.py) · [Range and archive driver](extra.c) · [Builds](io-build.json) · [All rows](io.jsonl) · [Verifier](verify_io.py)

This separate development screen uses the stock M, R and R0 libraries from 4H. It adds no candidate votes. All calls request regular level 1, one thread and a 1 GiB limit. The mounted exports were identified by their pinned commits and linked archive hashes. No actual worker count, allocation peak, rate or latency was measured. The original [4H file-descriptor adapter](../../phase4h/path/fd.c) checks seekable regular files or true FIFOs on both ends. The new helper exercises the public [range and archive interfaces](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/kolmo.h). The first build command used the lane directory and could not find 4H's root-relative adapter. No data ran in that attempt. Building from the repository root succeeded.

| Service | Input B | M output B | R output B | R0 output B | Accounting |
| --- | ---: | ---: | ---: | ---: | --- |
| Regular file | 67,109,121 | 1,555,837 | 1,555,837 | 1,555,837 | 17 blocks, nominal 4 MiB |
| Stream | 2,097,175 | 51,145 | 51,145 | 51,145 | 51,101 frames + 44 framing |
| 16 individual files | 10,025 | 8,432 | 8,432 | 8,432 | Includes each complete file frame |
| One directory archive | 10,025 | 4,641 | 4,641 | 4,641 | 4,224 store + 377 table + 40 extension |

Of 16 chunks, 12 were unique (6,397 B). The 3,791 B difference between the two last rows combines deduplication, metadata and shared compression. [Per-file costs and hashes](io.jsonl) stay separate.

## Interpretation

* **Regular files.** The 64 MiB + 257 B construction alternates text, integer records, tiled raster bytes and seeded binary data in one-MiB bands. Each band deliberately contains redundancy. It is a structured multiblock screen, with one example in S3. It cannot represent all large-data families. Full-frame and range reads were separate. The latter used the actual first block boundary from the emitted frame. A first-byte request, a 29-byte crossing, a 31-byte request with seven bytes left and an at-end read returned 1, 29, 7 and 0 bytes respectively on every writer's own reader. A start past EOF returned −16. The one-byte truncated frame failed with −1. Only success bytes are exposed by this adapter.
* **Pipes.** The writer used one-byte through 16 KiB writes including exact offsets immediately before, on and after 4 KiB and the first 1 MiB boundary. Kernel reads may coalesce. The stream carried 1 MiB, 1 MiB and 23 bytes in its three frames, plus 44 B of CZNS header, lengths and end marker. Exact output limits succeeded. With a limit of 2,097,174 B, each reader tested against its own stream returned −7 after emitting exactly the first 2 MiB. The emitted prefix matched the input. Treat this as partial commitment. Buffer or stage the output externally when atomic delivery is required.
* **Directory.** Sixteen paths under four directories include misleading extensions and four identical-content pairs. A temporary directory supplied the ordered list. The independent batch uses separate regular files with no directory metadata and the archive API stores names, modes, timestamps and chunk references. We checked every member, mode, timestamp and path on extraction. The fixed-width process envelope used to transport this list is outside both counts. Byte differences describe unlike services. The DDP1 metadata uses its own high-compression subframe and KEXT adds a trailer. See [dedup.c](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/core/dedup.c#L158-L169).
* **Coverage.** The nine cells have 9 full S3 reads, 9 full stream reads, 144 individual-file reads and 9 complete archive checks across the three unmodified reader libraries. Each writer also has six own range requests and one own short-limit call. Every full restoration passed direct byte comparison and SHA-256. Readers were exercised in new processes. Member extraction used one call per file, preserving any internal state within the process. No CLI directory traversal, user data, transfer, independent evaluation or candidate path was exercised. No bounded-memory claim follows from a successful return.

## Reproduction

Use a checkout containing the pinned libraries' Git objects and a clean development export per [4H's recipe](../../phase4h/a/BASELINES.md). Run from the repository root. Set `exports` to the directory containing the M, R and R0 exports and `out` to a new absolute scratch directory. A guarded execution that cannot establish an idle host must stop. Only the first command is needed to verify committed evidence. The optional replay keeps all fresh products outside the repository.

```sh
set -eu
a=research/native59/phase4i/a
g=research/native59/phase4cdef/guard.py
py=/opt/homebrew/bin/python3
"$py" -B "$g" "$py" -B "$a/verify_io.py"
"$py" -B "$g" "$py" -B "$a/io_run.py" build "$out" "$exports"
for arm in M R R0; do
  for group in directory pipe large; do
    "$py" -B "$g" "$py" -B "$a/io_run.py" "$group" "$out" "$arm"
  done
done
"$py" -B "$g" "$py" -B "$a/verify_io.py" "$out"
```

The offline verifier reconstructs source byte counts and digests, checks exact membership, settings and readers, reconciles costs and checks range and stream-prefix outcomes. Serialized products are not committed. Their digests can be reproduced only by fresh encoding. FIFO write sizes may vary with the kernel and linker inputs can change binary hashes. Compare outputs and restore evidence separately from those build details.
