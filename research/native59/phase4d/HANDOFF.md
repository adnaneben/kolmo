# Reproduce Phase 4D

[frame.c](frame.c) replaces only [the Phase 4B frame translation unit](../phase4b/frame.c). Keep its [header](../phase4b/frame.h), [sorter](../phase4b/sort.c), [inverse](../phase4b/inverse.c), [run coder](../phase4b/runs.h), [copy model](../phase4b/copy.h), Kolmo KRANS, CRC32C and parallel implementation. Compile with the original include locations plus `-Iresearch/native59/phase4b`. Each arm must link just one frame translation unit. The optional `P4E` macro calls externally declared `e4_delta` and `e4_restore` for DELTA only. All evidence here uses the scalar fallback.

## Verification

From this directory, run one command at a time with an idle queue.

```sh
sh audit.sh compat
sh audit.sh
sh audit.sh pairs
sh audit.sh large
CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all' sh audit.sh
CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all' sh audit.sh pairs
CFLAGS='-O1 -g -fsanitize=thread' sh audit.sh
CFLAGS='-O1 -g -fsanitize=thread' sh audit.sh pairs
```

The Mac sandbox declined `nice` priority changes. The audit also requests background thread QoS on Darwin. The [queue guard](idle.py) checks before each build and execution and interrupts on an active window. No controlled timing window was started.

## Unscheduled diagnostic proposal

The [benchmark manifest](benchmark-manifest.csv) lists the historical exposed Phase 4B panel under fixed policy 4 and three supplementary multi-block cases. Names in the synthetic panel refer to [inputs.c](../../../tests/independence/inputs.c). The source tar requires the exact [Phase 4B archive recipe](../phase4b/replay.sh) and matching raw hash. Supplementary inputs use [audit.c](audit.c) and [inputs.c](../../../tests/independence/inputs.c). The listed FNV and frame sizes are historical expectations or untimed checks. All 21 raw inputs were materialized and hashed. The original 18 matched the archived input sizes and FNV values. Check every raw SHA-256 again before scheduling. Any discrepancy stays separate.

Only the exclusive queue owner may schedule timing. Build the stock Phase 4B [cell adapter](../phase4b/cell.c) against A, an identical A2 copy, and B with the Phase 4D replacement. Use the same compiler and flags, no probe, and freeze raw, binary and frame hashes. The adapter exercises full capacity. An exact-capacity timing requires a separately verified adapter. Use at least five paired rounds, seeded order, rotating arms and all [acceptance controls](../../../docs/ACCEPTANCE.md). Retain each noisy, declined or failed cell. Measure both directions, combined throughput, latency, CPU, peak RSS and memory separately. Follow with independent inputs, physical AMD and Intel, production admission, provenance and the full qualification matrix. No queue, CI or release operation was started here.
