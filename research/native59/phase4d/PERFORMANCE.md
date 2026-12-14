# Allocations observed on macOS arm64

[Main traces](evidence/heap.csv) contain 65 pinned fixtures and four supplementary rows. The [128 MiB case](evidence/large.csv) ran separately. All figures below count requested live heap bytes in explicitly instrumented codec objects, including transform and KRANS allocations. Stack, caller buffers, allocator metadata, dynamic library internals, thread runtime, instrumentation and the test oracle are excluded. Pages need not be resident. No wall, CPU or process RSS measurements were taken.

| Input and policy | T | Phase 4B encode bound | 4D encode bound | Phase 4B peak | 4D wide peak | 4D exact peak |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 128 MiB zeros, copy | 2 | 134,217,728 | 0 | 134,217,728 | 0 | 0 |
| 8 MiB + 3, period 19, copy | 2 | 119,541,397 | 102,764,178 | 51,380,227 | 9,437,184 | 4,718,592 |
| 8 MiB + 791, smooth, predict | 2 | 34,605,463 | 26,216,064 | 34,605,463 | 26,216,064 | 17,302,336 |
| 1 MiB + 70,000, binary, small | 2 | 15,943,467 | 13,706,315 | 8,330,028 | 6,162,876 | 6,162,876 |
| 16 KiB binary, auto | 2 | 235,401 | 219,017 | 119,246 | 86,478 | 102,862 |
| 32 KiB smooth, mean | 2 | 136,000 | 136,000 | 136,000 | 103,232 | 136,000 |

- The encode bound fell on 68 rows. The two ties were the single-block DELTA and MEAN cases. Wide-output encode allocation counts fell in all 70 rows. Exact-output allocation counts fell in 68 and tied in two.
- Decode bounds fell on four lagged binary rows, from 81,924 to 65,540 bytes. The other 66 were unchanged. Decode allocation counts fell on eight rows.
- Each row is one observation. Multiple policies share inputs. Scheduling affects live peaks. These figures provide no speed verdict, cross-platform qualification or independent holdout evidence.

## Simultaneous calls

[Four pairs](evidence/pairs.csv) combine a text fixture and a binary fixture. Each call uses T1. The first two allocations rendezvous to force actual overlap. The guard refused each exact requirement minus one and accepted the requirement. For two decoders both the live heap and query were 1,631,803 bytes. The extra field uses an illustrative 98,765-byte charge plus unused decode buffer capacity. It does not measure actual thread or outer costs. The rounded columns exercise Kolmo's current step table as an arithmetic check on each total.

See [regressions](REGRESSIONS.md) for the gap between observed and reserved space.
