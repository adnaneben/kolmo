# Phase 3 pipeline cells

Claude controls scheduling, load, timing, paired reference inputs and noise
decisions. The launcher runs a single native process. It never submits a job.

## Freeze and preflight

From research/native59/phase3, supply a fresh absolute output path outside
the source tree. The freeze runs small untimed checks of both binary copies.
Verify the handoff digest independently and save the raw and frame hashes
with the paired rows. Maintain a separate scratch prefix per input.

```sh
queue/freeze.sh "$package"
(cd "$package" && shasum -a 256 -c SHA256SUMS)
shasum -a 256 -c "$package/source.sha256"
for variant in mixed fast split sampled adaptive; do
    "$package/cell.sh" native prep "${variant}_enc" "$prefix" 1 "$raw"
    for arm in native native-aa; do
        "$package/cell.sh" "$arm" check "${variant}_enc" "$prefix" 1 "$raw"
        "$package/cell.sh" "$arm" check "${variant}_dec" "$prefix" 1 "$raw"
    done
    shasum -a 256 "$raw" "$prefix.$variant.p3"
done
```

Prep writes a new frame exclusively after a round trip. Checks are untimed.
Every encode must match the prepared frame byte for byte and restore the
raw bytes. Every decode must restore the same raw bytes. A nonzero exit is
a failed cell. Recheck the recorded input hashes before accepting results.

## Exclusive Mac queue

```sh
"$package/cell.sh" "$arm" run "$stage" "$prefix" 1 "$raw"
```

Use native or native-aa and one of the stage pairs below. Each uses filter
4 on raw input of at most 128 MiB. Pair separately with the frozen reference
bwt18_enc and bwt18_dec cells at T1 on identical raw input.

| Encode | Decode | Requested coder | Chunk exponent |
|---|---|---:|---:|
| mixed_enc | mixed_dec | 0 | 0 |
| fast_enc | fast_dec | 5 | 0 |
| split_enc | split_dec | 0 | 16 |
| adaptive_enc | adaptive_dec | 7 | 0 |
| sampled_enc | sampled_dec | 0 | 0 |

The TSV fields are stage, threads, wall seconds, process CPU seconds, peak
RSS bytes, output bytes, restored, note. The timed scope includes scratch
allocation, one complete pipeline call and scratch release. Files and caller
buffers are prepared before timing. Peak RSS is the process high water mark
sampled immediately afterwards, including resident input, output and used
scratch pages. The note reports the arena reservation and actual frame filter, coder and
chunk exponent. A request can fall back to a different configuration. Verification
takes place after measurement.

Encode bytes include the full research frame with its 24-byte header. Decode
bytes are the original length. Keep stored and nonshrinking outcomes visible.
The driver applies no external fallback or outer container. A reference
decline has no comparable decode time. The research timings cannot establish
production acceptance, parallel scaling or a routing policy.

The sampled variant also admits worker counts 4 and 10 on decode. The same
T1 prepared input is used for all counts. Crew creation precedes measurement
and is included in the process peak. Only the inverse walk and permutation
construction can use workers. Require sampled=1 in the note for scaling
claims. A stored, direct or tiny result executes without parallel inverse.

## Paired transform cells

Use the same prefix prepared by Claude's frozen stage_bench-ref as window 2.
The interface also accepts sais_fwd (T1) or sais_inv (T1, T4 and T10) with
check or run. It verifies the column, primary and every sampled rank using
the reference interval. The SHA-256 input is the prepared column followed
by all one-based sample rows starting with primary, each little-endian u32.
Forward must match those bytes exactly and restore. Inverse consumes the same
prepared data in place. Hashing and verification are outside measurement.
Unlike the automatic pipeline, these cells use the reference sampling step.
Use the same raw inputs, record reference verification, and report both the
requested workers and number of available chains. Forward writes a separate
destination. The reference forward uses its input as destination.
