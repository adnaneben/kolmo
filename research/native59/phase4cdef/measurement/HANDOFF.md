# Optional P4X1 queue adapter

Only Claude's exclusive controller may opt into timing. No command below starts a measurement, schedules a job or writes to the queue. The adapter requires the integrated tree containing the [P4X1 builder](../build.sh) and both routers. Use a fresh output path outside existing packages.

## Freeze and preflight

Run from the clean, committed integration root while the queue is idle. Set PKG to a nonexistent absolute package path, RAW to an absolute input path and PREFIX to a new absolute prefix in a separate scratch directory. Preserve the SHA-256 of SHA256SUMS independently. The source list covers a superset of dependencies in the committed snapshot. Verify it from the matching source root.

```sh
set -eu
i=research/native59/phase4cdef
sh "$i/measurement/freeze.sh" "$PKG"
(cd "$PKG" && shasum -a 256 -c SHA256SUMS && cmp p4x-A p4x-A2)
shasum -a 256 -c "$PKG/source.sha256" >/dev/null
preflight() { python3 "$i/guard.py" nice -n 19 "$PKG/cell.sh" "$@"; }
for arm in A G H; do
    preflight "$arm" prep x4_enc "$PREFIX" 1 "$RAW"
done
for arm in A A2 G H; do
    for op in x4_enc x4_dec; do
        preflight "$arm" check "$op" "$PREFIX" 2 "$RAW"
    done
done
shasum -a 256 "$RAW" "$PREFIX".A.p4x "$PREFIX".G.p4x "$PREFIX".H.p4x
```

| Arm | Objects | Selection | Prepared suffix |
| --- | --- | --- | --- |
| A | ref | Policy 4 | .A.p4x |
| A2 | byte-identical A copy | Policy 4 | .A.p4x |
| G | full | f4_plan with model | .G.p4x |
| H | full | f4_safe_plan with model | .H.p4x |

Use fresh prefixes per input. Prep is exclusive-create and T1 only. Checks use background QoS on Darwin. Confirm all prepared file hashes, freeze the input manifest and schedule before any timing. Only inside the locked controller, replace check with run and set KOLMO_P4X_CLAUDE=1 for that process. This is an explicit opt-in, with queue ownership enforced operationally. The wrapper checks binary hashes and A/A equality. Keep the prepared files immutable. A2 reports A in its identical binary's metadata, so retain the outer arm name. Follow the [acceptance standard](../../../../docs/ACCEPTANCE.md) including at least five paired rounds, rotation, noise controls and individual failures.

## One cell

The argument order is ARM, mode, stage, PREFIX, T, RAW. Supported T values are 1, 2, 4, 8, 10 and 16. Each new process measures one direction. Encode includes routing, admission, internal allocations, thread creation, compression and framing at preferred capacity. Decode consumes the prepared frame and includes validation, admission and recovery. Both call the regular API with an unlimited budget. Output allocation, input loading, subsequent heap queries, verification and wrapper checks are outside the interval. Every encode compares the entire prepared frame and independently decodes it at T1. Every decode compares raw bytes. Mismatch exits nonzero.

Only run emits a successful TSV row. Columns are stage, requested T, elapsed seconds, process CPU seconds, cumulative process peak RSS in bytes, output bytes, restore flag and metadata. The raw verification buffer stays resident on decode. RSS includes process startup and input staging. The heap figure is a separate query, excluding caller buffers, runtime and allocator overhead. The planned route may fall back to raw. Record all return codes and SHA-256 values externally. This adapter supplies neither a physical-memory guarantee nor timing results.

## Local smoke check

Linked the adapter against the integration peer objects on macOS arm64. The guarded untimed events.jsonl preflight above passed three preparations and eight checks, including the identical A2 control. The 18,481-byte A frame hashed to `7ea0207f0a6d367f3e5bafe7c876a58a035bf07cfe90ab998895bbfffff9a11a`. G and H each emitted 14,684 bytes with digest `ecba2185f628c2cbc4ba53894414dd0d6cb15574ca6ab5cbf6c22d5ac92f8e0e`. The sandbox refused process priority changes. The driver verified background QoS. The isolated freeze was syntax-checked only. No timer, resource sample, queue launch or controller was invoked.
