# E · Compact KLZH2 heads on short blocks

**C for peak direct encoder requests on these M calls. D for the complete RC panel and for end-to-end performance.** The RC maxima tie. There is a distinct C result for the eligible lengths on both RC pins. A warm-cache penalty prevents an unconditional recommendation. No changed frame format, registration, production edit, architecture claim, independent evaluation or timed run.

[Preregistration](PLAN.md) · [implementation](build.py) · [harness](run.c) · [ordered calls](evidence/serial.csv) · [concurrency](evidence/group.csv) · [faults](evidence/deny.csv) · [binaries and provenance](evidence/builds.json) · [separate large-file controls](path/README.md).

## Hypothesis and proof

The finite earlier history of [Ziv and Lempel](https://www.itsoc.org/publications/papers/a-universal-algorithm-for-sequential-data-compression) suggests matching the *address width* to the reachable history. The concrete width choice and proof below concern Kolmo's parser only. The historical comparison here includes Adnane Aqartit and contributors' Apache-2.0 [KLZH2](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/algo/klz.c#L160) and [4G tickets](../../phase4g/memory/grant.h). The overlay reuses the project's own parser deliberately. No independent replacement of codec 18 is claimed. The relevant loop digest is identical across the three sources.

For 16 ≤ n ≤ 65,536 and KLZH2 internal levels 1 and 2 only, keep every bucket and the complete hash function but store absolute match positions in one zeroed slab split into two uint16_t arrays. With h = 16 or 17, their combined request is 2 × (2^h + 2^(h−1)) bytes instead of twice that. Both start with the same zero-position convention. Each loop writes pos or pos+1 under pos+9 ≤ n, or start+2 and the last positions strictly before a completed match end with bytes still available. Every stored position is below n. Consequently each later lookup, comparison, offset and match length is identical by induction. No wraparound, sentinel change, rehash or more aggressive match pruning. Larger calls, KLZH classic and the other sublevels use stock. A conservative bypass at 65,537 also tests this boundary. The role mapping in [native.c](https://github.com/adnaneben/kolmo/blob/8e2d15029a09eebb9060f473a774c944774304c8/src/codecs/native.c#L36) makes the internal sublevels distinct from CLI levels.

## Results and counterexample

Six optimized direct builds each took the same ordered 12 calls. On each pin 11 successful slab payloads (27,668 bytes total) matched stock by binary comparison and hash and restored exactly. The 65,535-byte random control declined on both arms for every pin. Neither storage fallback nor framing is included. These results concern KLZH2 primitive bytes only.

| Direct encoder requests in bytes | M stock | R stock | R0 stock | Slab on each pin |
|---|---:|---:|---:|---:|
| Maximum live, entire sequence | 1,835,092 | 1,048,596 | 1,048,596 | 1,048,596 |
| Maximum live, eligible sizes | 1,835,092 | 1,048,596 | 1,048,596 | 655,380 |
| Cumulative requested | 8,060,079 | 10,026,095 | 10,026,095 | 7,076,975 |
| Idle after last call | 786,496 | 0 | 0 | 0 |

M's ordered peak fell 42.86%. Part of this gain is the absence of prior TLS retained by M. In particular, 65,537 is an unchanged bypass yet still cheaper on the slab sequence because earlier calls left no resident heads. Stock R and R0 have no such cache. The bypass therefore ties their maximum and blocks a broad peak-reduction conclusion. Decode requests total 44,979 B in each build. Only previous cache retention differs during reads.

**The unfavorable case is repeat work.** At index 1 M's warm cache requests 29,271 B and the slab requests 225,879 B. At indices 4 and 5 the pairs are 29,271 vs 422,487 and 29,086 vs 422,302. For a sequence of k eligible jobs on one cold thread with its two heads fully reusable, the stock head-only request is 4H + 64 B once and the slab requests 2Hk B, H the total slots. Beyond two consecutive uses the slab loses on head requests. At 4,097 B and sublevel 1 stock instead retains cached heads and allocates both temporary heads, which makes the memory trade unusually favorable. Test a caller-owned compact slab with an explicit lifetime and exact sparse clearing before considering rollout.

## Concurrency and safety

[Meter](meter.h) tracks each wrapped allocation across KLZ, KHUF, KRANS and par, including pthread key destructors. The counters cover direct requested heap bytes only. The 4 MiB sequential ceiling is a defensive diagnostic bound. The live concurrency sample occurs at the final head request or second decode request. The last caller reaches the barrier while others hold their allocations. The sum of individual peaks is reported separately. All 44 cohorts and 200 concurrent calls passed. The ASan+UBSan and TSan candidate cohorts matched the optimized candidate rows with no emitted diagnostic or suppression.

| Ten independent M callers on 4,097 B each | Stock live sample | Slab live sample | Stock reservation | Slab reservation |
|---|---:|---:|---:|---:|
| Encode | 8,029,000 | 4,096,200 | 37,679,836 | 25,882,716 |
| Five encode and five decode | 4,018,935 | 2,052,535 | 29,774,316 | 23,875,756 |
| Decode | 8,870 | 8,870 | 21,868,796 | 21,868,796 |

Fresh single-job workers use sublevel 2, n = 4,097. Reserve 12 × (floor(n/3)+2) sequence bytes, then the larger of heads and post-parse streams. Stock additionally reserves TLS including a second pair for cache-allocation fallback. Streams include literals, codes, extra bits, temporary Huffman bytes and the larger of KHUF workspace and KRANS stage plus word chains. Decode charges n+32 and 3 × (floor(n/3)+1)+1. The [driver](run.c) adds two guarded buffers, configured 2 MiB worker stack and 64 KiB provisional allowance per worker plus 64 KiB per cohort. One batch ticket checks capacity−1 rejection, cancellation before start, exact admission, extra-byte refusal and release after every join. Model thresholds are specific to this witness. They exclude physical footprint, mappings, actual stack use, alignment, allocator overhead, harness, untracked TLS, concurrent library users and OS activity. This does not validate process-wide memory, a simultaneous system service, cancellation mid-call, or single-file scaling. Preserve [#150](https://github.com/adnaneben/kolmo/issues/150), [#146](https://github.com/adnaneben/kolmo/issues/146), transformed expansion, nested declarations, retained fallback costs and the [previous restrictions](../../phase4i/f/INTEGRATION.md).

First M slab fault injection exposed a harness assertion. The sequence allocation could fail before the slab selector executed. [prior.patch](prior.patch) reconstructs this initial driver. Its successful serial and concurrent rows were retained. Only the fault stage resumed with the selector assertion corrected, reusing the original compiled codec objects. The nine direct encoder ordinals and two decoder ordinals all failed cleanly under denial and all immediate retries matched at the original cap. The meter checks canaries. Failed destinations must still be discarded. A failed encode returns zero, indistinguishable here from a normal decline. No recursive failures, failed thread startup or claims about physical capacity.

## Reproduction and limits

On the authorized idle host run the guarded offline [verify.py](verify.py). It joins both E and path receipts, without generating data. The parent manifest separately protects all files. The exact SHA-256 records identify the original binaries. A separate newly approved rebuild would use build.py EMPTY_SCRATCH from this directory with the three Git pins present. In each generated directory call ./run MODE ../M-stock-O/03.bin, first M-stock-O then M-slab-O (both mode), the R/R0 pairs (serial mode) and M-slab-A and M-slab-T (cohort mode). Save stdout and stderr separately as raw.csv and err.log. The initial run used prior.patch. A clean corrected reproduction needs no fault-only resumption. [collect.py](collect.py) checks within-pin binary equality before writing receipts. No generated payloads or compiled artifacts are committed.
