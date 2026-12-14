# Phase 4E experiments

[Recorded checks](README.md#evidence-from-14-december-2026) use generated
development data. The [benchmark manifest](benchmark-manifest.csv) pairs each
entry point with its saved output and scope.

| Question | Controlled comparison | Outcome |
| --- | --- | --- |
| Do different implementations compute the same bytes? | Backward differences, independent cumulative sums and injected mismatch positions against each callable backend | 16,460 difference/restore and 28,929 prefix cases per executed direct or dispatch path |
| Does splitting at arbitrary offsets preserve carries? | Six sizes per build, including three bytes across ten shards, against a serial oracle | All 18 shard rows passed across six builds |
| Does substitution change the complete frame? | Original, portable overlay and dispatch overlay at 1, 4 and 10 requested workers | Nine exact matches and nine verified restorations |
| Did the compiler emit the intended operations? | Scalar, ordinary optimised C and explicit intrinsics | Static evidence for both target families, detailed in [assembly findings](README.md#assembly-findings) |
| Can the GPU path be compared? | Device discovery before shader compilation | Unavailable |

The frame input alternates smooth differences with periodic copies. It forces
both modified paths in one frame. It gives no evidence about their frequency
on independent data. A sanitizer build or a repeat of the same input adds
coverage without adding an independent corpus item.
