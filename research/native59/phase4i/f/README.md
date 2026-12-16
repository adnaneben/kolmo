# F · concurrent KLZH2 and exact KRANS

**Keep retained cache reservations until teardown.** A failed cache
request can leave the frame unchanged and increase peak requests. Explicit
trim releases the idle memory but more than doubles cumulative requested
bytes on this sequence. Neither policy is proposed for shipment.
[Issue #150](https://github.com/adnaneben/kolmo/issues/150) stays open.

## What changed since 4G

[The prior exact writer](../../phase4g/k/README.md) ran full KLZH2 calls
on fresh threads one at a time. [The prior admission test](../../phase4g/memory/README.md)
held reservations without executing the short-cap jobs. This test runs
independent single-worker KLZH2 calls on 1, 2, 4 and 10 persistent outside
threads. Each gets a distinct generated input and separate raw, frame and
restoration storage. The [frozen matrix](PLAN.md) and [generator](vectors.h)
were committed at 254fd006 before evaluation. No holdout or timing work.
The payload is a complete KLZH2 stream with its own headers and extra bits.
No enclosing file or public container is counted.

[All ordinary schedules](evidence/schedules.csv) include every refusal and
retry. On ten threads the same 70 calls succeed, the ten noise inputs
decline, and 180 of 210 rANS trials borrow dead literal storage under
either policy. All 30 remaining trials use allocated destinations in the
750-byte case. No warm-state byte differences.

| Ten workers, eight jobs each | Retain | Trim after each job |
|---|---:|---:|
| Full reservation, B | 48,438,080 | 40,573,440 |
| Admitted at reservation minus one byte | 9 | 9 |
| Most codec bytes held together at the barrier | 18,679,360 | 328,000 |
| Most idle codec bytes held together | 18,351,360 | 0 |
| Highest individual live codec bytes | 2,016,659 | 1,230,195 |
| Requests | 690 | 830 |
| Cumulative codec bytes requested | 31,564,150 | 66,958,070 |

The barrier is **a simultaneous sample** at sequence allocation. It misses
later allocations. Per-worker peaks may occur at different times. Live
codec bytes include 16 bytes per trace header. Cumulative bytes exclude
the headers and include denied requests where applicable. Even the largest
individual peaks here come from a rejected noise trial.
[Worker zero](evidence/lifetime.csv) shows both schedules by step.

At level 1 and 4,097 bytes, the long table qualifies for reuse but the
short table needs a block of at most 4,096 bytes. The parser retains the
long table yet takes **two** temporary tables. With the sequence array,
metadata and trace headers this peaks at 671,908 B. Subsequent level 2 and
level 5 jobs grow retained state to 1,835,136 B per thread (1,835,072 B
excluding trace headers), even across a return to a 750-byte block.

## Controlled failure and recovery

[All 69 ordinals](evidence/faults.csv) were denied individually in worker
zero at two workers with retention, cap 9,687,616 B. Worker one keeps its
sequence allocation live at the exact failure point. Both workers repeat
that step without injection before continuing on the same threads.
The ordinary sequence defines the ordinals. The experiment does not
recursively fail new fallback allocations or inject pthread failures.

- **6 preserved results.** At ordinal 22 the replacement short slot
  fails after the new long slot succeeds. The two temporary heads plus
  surviving cache raise that step's peak from 835,970 to **1,343,648 B**.
  The stock-identical 85-byte frame survives. A 524,384-byte cache
  remains until a successful retry restores 786,544 B.
- **42 encoder failures and 14 reader failures.** Discard failed output.
  All 14 complete encoder outputs still pass separate stock reads. Each
  retry and every unaffected peer reproduce the ordinary result.
- **7 already declined.** This includes the 132,096-byte KHUF scratch
  request. These return zero before and after injection. No raw pass or
  successful zero-byte result is inferred.

[All hashes](evidence/vectors.csv) are keyed by primitive, worker and
step. [The checker](verify.py) reconciles each attempt against that key
before deduplicating. Missing payload or restoration is marked with a
dash. Out of 1,770 KLZH2 attempts, 1,510 positive payloads match the
[separate stock build](stock.c) byte for byte, including those with
injected reader failures. All 1,510 pass stock decoding and 1,496 pass
immediate traced decoding. Stock checks also cover ordinary refusals.
The direct KRANS test separately checks 16 adjacent successful slices,
16 one-byte overlaps and 16 one-byte-short disjoint slices, in both
address orders. It compares the whole backing allocation including the
input, guards and unused suffix. No changes on either type of refusal.
Each actual internal KRANS call checks range separation too. These
contracts assume valid immutable input and the 4G flat 64-bit address
model. They do not permit arbitrary aliasing of full KLZH2 caller buffers.

## Admission argument and scope

[The harness](run.c) uses the 4G [ticket pool](../../phase4g/memory/grant.h).
Before creating threads the coordinator takes all configured 2 MiB stacks
plus a provisional 64 KiB allowance each. It admits jobs in index order,
charging 26,720 B per worker for both directions' input, output, guards
and slack, plus an a priori codec envelope. The same ticket stays live
through all jobs, reader work and cache cleanup. Every traced allocation
checks its remaining envelope. A natural pthread destructor or explicit
detach and free after each job must leave zero live bytes by join.
At one byte short the admitted workers actually run. At 2, 4 and 10
the denied worker then runs under the same cap after joins. At one it
cannot fit. All tickets return to zero. Fairness, cancellation, partial
starts and multiprocess contention are outside this ordered test.

The envelope applies **only** to this level set, maximum length 8,192
and these source versions. Including headers, charge the 80-byte table
descriptor, 1,048,592-byte lazy head and, for retention, 786,464 B of
fast heads. With trim only one parser's persistent slots can be present,
so the larger lazy slot covers either. A lazy fallback can only replace
an unavailable lazy slot. The fast parser can instead duplicate its
heads. Add 32,800 B for the sequence array and 786,464 B for the larger
of temporary parse tables, stream scratch or decoding. The lazy chain
is at most 32,784 B. A single segment needs at most 189,673 B of stream
storage including KHUF scratch and headers. The rANS destination when
needed fits the same scratch allowance and these routines execute in
sequence. The two decode buffers fit below 17,000 B. This conservative
sum gives 2,654,400 B with retention and 1,867,936 B with trim. Neither
value is a measured minimum.

These are requested-byte and reservation results. Exclusions include
the coordinator, instrumentation counters and files, separate stock
replay, thread runtime, allocator overhead, guards on thread stacks,
sanitizer costs, fragmentation and resident memory. The cushion is
provisional. No physical pressure test, speed claim, public file, buffer
or stream proof, universal level bound, codec 18 declaration change or
static retry decision follows.

## Provenance and replay

Kolmo sources by Adnane Aqartit and contributors, Apache-2.0. Pinned
[inputs](inputs.sha256) include 4G's generated private caller, exact
writer and pool. The four production source and header pairs matched
main 8e2d1502 byte for byte. The stock executable compiles the unmodified
production sources at O2, outside the pool. Only the private build adds
trim and heap instrumentation. No new external compression code.

On Darwin arm64, Apple Clang 21.0.0 and Python 3.9.6, optimized, ASan
plus UBSan and TSan runs each passed the entire matrix and reproduced
all five evidence files, including the [trace hashes](evidence/summary.txt).
This is local coverage only. No leak sanitizer or cross-ISA claim.

Run one guarded batch at a time from the repository root. Use the shared
development serializer in addition to the guard if other lanes are active.
The script requires a new scratch directory. Keep assertions enabled.

```sh
set -eu
f=research/native59/phase4i/f
g=research/native59/phase4cdef/guard.py
w=$(mktemp -d /tmp/kolmo-f-replay.XXXXXXXX)
check_f() {
    FLAGS="$2" ASAN_OPTIONS=detect_leaks=0 TSAN_OPTIONS=halt_on_error=1 \
        python3 -B "$g" sh "$f/run.sh" "$w/$1"
    python3 -B "$g" python3 -B "$f/verify.py" "$w/$1"
    diff -ru "$f/evidence" "$w/$1/evidence"
}
check_f opt '-O2'
check_f asan '-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all'
check_f tsan '-O1 -g -fno-omit-frame-pointer -fsanitize=thread'
```
