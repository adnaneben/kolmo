# Regular files and real pipes

[Per-cell input, frame, restored SHA-256, byte counts and limits](paths.jsonl) · [Toolchain and binary digests](binaries.json) · [File descriptor adapter](fd.c) · [Matrix and verifier](paths.py)

The comparison uses the ordinary level 9 buffer jobs already produced by [the control panel](../control_panel.py). Each anchor must match the generated input, generator seed, pin label, thread request, level, rebuild bit, 1 GiB memory budget, destination capacity, clean/trace parity, result SHA-256 and all three reader hashes before the paired file or pipe test starts. The test never writes an anchor. Only the generated fit keys empty, one, ties, text, events, x86, offset and crossing are included here. A separate level 1 screen covers the size boundary. Exposure is permanent.

The adapter links the same static **stock** libraries. It calls the public APIs directly, since the CLI takes a clock sample even in quiet mode. Both descriptors must be regular files for the file API and FIFOs for the pipe API. Temporary files start empty. The parent captures pipe bytes as uncommitted scratch. All processes request one worker. The Apple driver requires background thread QoS. These are size and correctness tests.

* Regular files use `kolmo_compress_file` and `kolmo_decompress_file` on stable scratch files. These are real file operations even on inputs smaller than the CLI’s 8 MiB file threshold.
* Pipes use `kolmo_stream_compress` with 1 MiB segments and `kolmo_stream_decompress_limited` with the expected total output. A zero output limit is the API's unlimited sentinel. For the empty case exact zero output is validated after reading. These calls exercise explicit CZNS streaming. Default CLI pipe buffering up to 256 MiB is outside scope.
* The process memory limit and encoder parameter are 1 GiB. The constrained tests explicitly lower them in a fresh process. The stream decoder also receives its limit directly. Only the one-shot buffer encoder takes an external destination capacity, `2*n+4096`. The file API writes to an empty seekable destination. The stream writer uses `kolmo_bound` per segment. The harness checks final sizes after success. No equal scratch, physical peak, latency or thread-scaling claim follows.
* Every new successful result is read on M, R and R0 through the same path. Each restore must match the original bytes and SHA-256. The stream parser charges the 12 B header, each 8 B length, complete member frames and 8 B terminator. The empty input has no member. A one-segment stream costs 28 B beyond its inner frame. One byte beyond 1 MiB forces a second independent frame and total wrapper cost of 36 B.

## Results

**All 153 path-specific reader checks passed.** All 24 regular-file writes matched their paired buffers byte for byte. All 18 single-segment inner frames matched the corresponding buffers too. There is no new product comparison here. The side experiment tests only the three incumbents.

| Fit family | Level 9 one-shot bytes | CZNS bytes | Final one-shot route |
| --- | ---: | ---: | --- |
| empty | M 32, R and R0 52 | 20 | M empty, RCs store |
| one | 53 | 81 | Store |
| ties | 85 | 113 | KLZMA |
| text | 8,622 | 8,650 | BWT 18 |
| events | 5,608 | 5,636 | BWT 18, transform 5 |
| x86 | 8,594 | 8,622 | Graph |
| offset | 70,360 | 70,388 | KLZMA |
| crossing | 199,856 | 199,943 | KLZMA, transform 1 |

The 1,048,577 B crossing witness grows by 87 B. Its first segment costs 199,854 B, the one-byte terminal segment costs 53 B stored, and the wrapper costs 36 B. A one-byte-short total output limit raises **−7 after 1,048,576 bytes have already reached the pipe** on each stock reader. Those bytes match the first segment of the input. A caller requiring all-or-nothing delivery must stage the sink until success. This check discarded the partial output.

For the single-frame 88,657 B events case a one-byte-short output limit raises −7 with no pipe bytes. File and stream readers restore the exact input at a memory budget of 6,468,504 B. One byte below that declaration yields −12 with no sink bytes on all three systems. These tests use each system's own frame and are additional to the three-way cross-reads above.

The isolated S3 screen uses 67,108,865 zero bytes, ordinary level 1 and one requested worker through regular files only. All three writers produce 263,637 B in 16 KLZ blocks and one stored tail. All nine reads restore the file. This exercises the size boundary on highly uniform data. No level 9 S3 or candidate coverage follows from it.

## Reproduction

Use the same pinned libraries as [the ordinary controls](../a/BASELINES.md) and the existing fit scratch from the same replay. Set `LIBS` to the control build root containing M, R, R0 and `FIT` to the directory containing `text.M.9.1.0.json`, its adjacent binary and the other fit anchors. Use fresh output. Do not overlap any workload on the same host.

```sh
set -eu
g=research/native59/phase4cdef/guard.py
p=research/native59/phase4h/path/paths.py
python3 -B "$g" python3 -B "$p" verify
OUT=$(python3 -B "$g" mktemp -d)
python3 -B "$g" python3 -B "$p" build "$OUT" "$LIBS"
for group in small typed split large merge
do
    python3 -B "$g" python3 -B "$p" "$group" "$OUT" "$FIT"
done
cmp "$OUT/paths.jsonl" research/native59/phase4h/path/paths.jsonl
```

The script pins the generator Git blob to `6dc82271bb32519d0a747d06cd5956b76f91d188`. The detached development checkout read that exact object from commit `68d6982a` in scratch. The integrated replay imports the identical committed generator. The executable manifest records the compile arguments with output roots normalized and the exact library and executable digests. Compare regenerated binaries under the recorded toolchain separately from wire parity.
