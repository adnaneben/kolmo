# Regression and failure record

## Heap admission in the standalone prototype

[First estimate](evidence/heap-agnostic.csv) and [revised estimate](evidence/heap-planned.csv) use the same 154 jobs. The first version allowed for sorting even when a job needed only direct run coding. Planning before allocation reduces the bound in 53 jobs and leaves it unchanged in 101. For 128 MiB of zeros under policy 3 with 16 requested workers, the reservation fell from 1,023,440,016 to 134,217,728 bytes. The observed explicit heap peak for that case was 134,217,728 bytes in both versions. This corrects an overestimate. It does not demonstrate reduced RSS or faster execution.

The Linux [probe](heap_probe.c) wraps malloc, calloc and free in linked objects. Each call asserts the live byte count returns to the starting value and the peak fits the queried bound. The tests require rejection at one byte below each positive bound before any new heap allocations, success at the bound, and identical frames at exact output capacity. All 154 encode checks and 80 positive decode budgets exercised the short-budget path. The other 74 decode cases used zero explicit scratch. Thread interleavings affect measured peaks. Compare bounds and outcomes rather than requiring identical peak columns.

Run `sh heap-test.sh` with GNU ld. The command compares the emitted frame records against the historical fixture. See [design](DESIGN.md) for excluded memory. Remaining work includes physical high-water measurements, stack and allocator accounting, simultaneous calls, real codec integration and independent verification of [#150](https://github.com/adnaneben/kolmo/issues/150).

## Other failures

- The original guarded N4 comparison and its two historic synthetic losses stand. The new P4B1 prototype lost all nine repository cases. See [exact sizes, failed capacity handling, coverage and sanitizer limitations](RESULTS.md).
- The [first hosted macOS build](https://github.com/adnaneben/kolmo/actions/runs/49308770124/job/151720319570) failed at compile time because the strict POSIX namespace hid the Darwin peak-RSS field. The adapter now requests Darwin extensions on Apple only. Both Linux producers succeeded in that run. Peer reads were skipped.
- Retain the [eight individual decisions](EXPERIMENTS.md), including stock-reader rejection and decode slowdowns. Neither additional GIF control is qualified.
