# Concurrent P4X1 memory admission

**Retain the isolated prototype. Incomplete for production. Keep [#150](https://github.com/adnaneben/kolmo/issues/150) open.** This extends the [earlier admission calculations](../../phase4cdef/resources/README.md) at `d9377d62`. Only generated development inputs are used. Nothing changes the shipping planner, governor, codec, registry or container. No timing, speed, physical memory or system pressure result is inferred.

## Observations

The same 32,768 generated rows of four integers take 360,448 raw bytes. The production table v2 writer with comma delimiter, four fields and no formula discovery produces 393,324 bytes. Expansion is 32,876 bytes, larger than the older 16 KiB allowance. We explicitly request flag 4. We do not predict the shipping planner's route. [frames.csv](frames.csv) pins raw, transformed, entire private frame and restored SHA-256 digests.

| Case | Full P4X1 bytes | Staged encoder need | Rounded encoder | Decoder need | Rounded decoder |
|---|---:|---:|---:|---:|---:|
| Table, forced model 6, T1 | 1,676 | 56,233,278 | 56,431,616 | 55,448,274 | 56,431,616 |
| Table, forced policy 4, T1 | 171 | 17,006,003 | 18,295,696 | 11,933,213 | 12,937,008 |
| Four 1 MiB blocks, policy 0, T4 | 1,221 | 72,687,020 | 73,182,784 | 29,689,048 | 30,769,552 |

All frame sizes include the 20-byte P4X1 header, with the nested stream inside. These private frames have no outer table metadata or production memory field. The T4 row charges all four workers on each side and starts three real helpers each way. Its rounded decode schedule is distinct from the minimum T1 declaration. The common single-run cap is the larger rounded amount for the chosen encoder and reader. For each successful capacity the harness executes both directions under that same pool cap and asserts complete frame identity and exact reconstruction. For the two table cases, exact output sizes work, one byte less fails, and preferred output bypasses staging. The encoder heap bound includes a full nested attempt at the raw-fallback capacity. On model 6 that costs 393,340 additional bytes. A one-byte-short frame row records a refused attempt.

## Concurrent allocations

[schedules.csv](schedules.csv) records exact-cap runs. Ten model jobs on this input give the following byte counts. Each has its own raw buffer, transformed slot, frame, model and transform scratch. Each encoder also has a staged nested output. A barrier holds all ten zero-initialized model allocations live at once.

| T1 jobs | Codec heap | Simultaneously live tracked requests | Total admission | Granted at total minus one |
|---|---:|---:|---:|---:|
| 10 pack | 444,407,020 | 540,705,900 | 562,332,780 | 9 |
| 10 read | 440,473,620 | 532,855,820 | 554,482,740 | 9 |
| 5 pack, 5 read | 442,440,320 | 536,780,860 | 558,407,760 | 9 |

The same checks run at 1, 2 and 4 jobs, omitting a redundant single-job mix. In race rows, the capacity column gives the nominal pack capacity. Readers retain only the actual 1,676-byte frame. The tracked total includes requested caller bytes, the enclosing buffer and the whole transform arena. The sum is exact at the barrier. In the T4 rows a zero peak suppresses the scheduling-dependent sample. The logged number of calls counts outer allocations including the arena, excluding suballocations in it. A batch's rounded column is a diagnostic for that whole schedule. It never becomes a per-frame declaration.

[grant.h](grant.h) is a nonblocking process-local reservation primitive shared by these jobs. The caller supplies an immutable resolved cap. Zero admits nothing. The compare-and-exchange loop checks against subtraction before adding. Even the first job must fit. Tickets are single-owner and must never be copied or forged. A second take into a live ticket and a second give on an emptied ticket fail. The boundary checks also cover exhaustion at UINT64_MAX. There is no fairness, waiting policy, automatic memory sampling, cancellation or multiprocess arbitration.

The submitting thread takes the combined worker-stack allowance first. Contenders then race on the same pool for their own remaining work. No ticket is released until all attempts finish. At one byte short exactly one ticket is refused. The successful reservations are held without doing codec work in this negative test. At two or more jobs the denied worker then runs at the unchanged cap after its peers release. A lone job cannot fit until its cap is restored. At the exact sum every contender performs real work. All tickets are returned, including the stack allowance after joining. A partially started worker group is outside this harness.

## Accounting and failures

- The [planner](../../phase4cdef/resources/admission.h) charges eight-byte-rounded raw, frame and padded transform capacities separately. It queries the codec at the actual immutable stream length with the actual worker count. The test uses a trusted generated copy to know the length and exact policy costs before submission. Production would need an earlier reservation for transform discovery or a safe upper bound before running it. Never plan just against raw length.
- At 119,290,084 raw bytes the flag 4 format maximum reaches 128 MiB. One byte more of stream is malformed at that raw length and valid but outside P4X1 one raw byte later. At 128 MiB raw the format permits 151,011,328 bytes. These are length assertions only. The writer withholds a further 64 bytes. Skip an unsupported candidate at encode. Never reinterpret a historical decoder's stored choice.
- The fixed 8 MiB per-job arena is for this generated table only. [slab.h](slab.h) supplies backing storage to the real TLS cache. The logged aggregate bump offset counts alignment and stays charged until `zs_trim` and slab disposal. On one pack, 3,355,601 bytes served the writer and 3,089,026 remained cached. On one read those numbers were 159,408 and 131,092. They are subsets of the slab. The test asserts on any unexpected growth. Generic table allocation failures, variable columns, formula discovery and arbitrary-input bounds are unresolved.
- Each worker is charged a configured 2 MiB pthread stack and a provisional 64 KiB cushion for allocation headers and runtime costs. There is a live 64 KiB enclosing buffer per job as well. This models retention during an inner call. It does not exercise production nested rebuilds. No maximum on runtime overhead, stack guard pages, fragmentation, sanitizer overhead, allocator caches or RSS has been established. Test vectors, verification files, digest checks, coordinating thread and tracer metadata are outside the request counts.
- For the fixed minimum T1 reader, round up using production `kmem_code` and `kmem_declared`, reject saturation, and gate publication on both the unrounded encoder need and that rounded reader figure. The harness checks the exact cutoff and one byte short, then budgets any faster schedule separately. No experimental field is written on wire.
- At the staged writer and reader, one failed request per run covers every outer and private codec allocation in the two T1 table examples, including slab acquisition, staging and model or recursive sort scratch. Each failure discards output, trims any cache, verifies zero tracked live bytes and returns the reservation before a successful rerun on the same cap. Model 6 covered 7 writer and 6 reader sites, policy 4 covered 15 and 6. Concurrent failure injection inside helper jobs and exhaustion inside the table writer remain open.

## Integration and architecture gaps

Follow the [documented production paths](../../../../docs/MEMORY-MODEL.md#decoder-metadata-and-stream-buffers) separately. A public buffer reader must account for offset arrays and optional sorting. Regular files add a header and index copy, worker buffers allocated before reservation, and retained caches. Streams have shared offsets, compressed input and output windows, including their single-block fallback. Still needed are same-cap public file, buffer and stream round trips, nested historical restoration, real allocator and resident peaks under controlled pressure, cancellation, retry, and a bound over all accepted transforms. Reject any decrease to shipping declarations on this evidence. Static QLFC retry stays disabled. The [prior capacity finding](../../phase4cdef/resources/README.md#legacy-capacity-disposition) remains unresolved.

This run covers local Apple arm64, Apple Clang 21, and the native selector reporting NEON. A selector string does not prove every kernel ran. The [earlier architecture record](../../phase4cdef/architecture/README.md) documents Linux x86-64 SSE2, AVX2 and AVX-512BW and Linux arm64 NEON, plus earlier cross-reads. Those tests used different fixtures and no 4G pool. They do not qualify this code. Neither separate physical Intel and AMD machines nor independent ARM hosts have exercised this schedule here. Require scalar fallback, runtime ISA availability and unsupported-path checks, T1/T4/T10 reciprocal reads of the exact frames and cap accounting on each target, and independent host provenance before extending any claim. GPU and translated execution are out of scope.

## Reproduce

From the repository root, on an idle test host with the Mac quiet-window guard satisfied, use the commands below separately. A failed assertion or guard aborts the run. The default compares both pinned CSVs. Only an explicit `save` replaces them. Scratch artifacts are temporary. The bounded mode keeps the T4 job and both table fixtures, limiting the simultaneous-job matrix to 1 and 2.

```sh
p=research/native59/phase4g/memory
sh "$p/check.sh"
G4_BOUNDED=1 CHECK_FLAGS="-O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all" sh "$p/check.sh"
G4_BOUNDED=1 CHECK_FLAGS="-O1 -fno-omit-frame-pointer -fsanitize=thread" sh "$p/check.sh"
```

The initial optimized run passed all 23 schedule rows and frame checks. The bounded ASan/UBSan run matched its subset and all three digests. The bounded run also compiled the separate [stock reader](stock.c) from uninstrumented Phase 4B and P4X1 sources with the original table cache at O2. It decoded the private frames at T1 under the same staged-pair cap less the charged non-codec costs, compared the entire raw output and checked refusal one byte below nonzero codec heap need. Its outer allocation behavior is unmeasured. This is a local reference cross-read and does not test the shipping CLI. No LeakSanitizer claim.

The bounded TSan run matched all 17 selected schedules and the pinned three-frame digest manifest. It saved each successful capacity separately and passed all seven stock reads in the extended [verifier](verify.py). Each process receives the corresponding common cap less the non-codec charges, including the T4 allowance for the four-block case even though the stock reader runs T1.

| Encoder output | Common cap for both directions in bytes | Stock reads |
|---|---:|---:|
| Model 6 staged, direct and exact | 56,431,616 | 3 |
| Policy 4 staged | 18,295,696 | 1 |
| Policy 4 direct and exact | 16,777,216 | 2 |
| Policy 0 T4 staged | 73,182,784 | 1 |

A process-status query while waiting for TSan was denied. The generated files showed forward progress and the command exited successfully. An early compile-only shell probe misplaced the end-of-options marker and stopped before compilation. Correcting that invocation passed. macOS denied the nice adjustment. Worker and coordinator background QoS assertions passed. Compiler priority is unverified.
