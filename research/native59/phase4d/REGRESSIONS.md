# Limits and open work

- The [8 MiB + 3 periodic example](PERFORMANCE.md) shows why admission remains conservative. Each block might reject copy reduction and need a complete suffix sort. The planner has no proof of the eventual reduction when workers start. Its 102,764,178-byte bound exceeds the wide observed peak by over tenfold. The recursive class bound can also overestimate actual bucket sizes. A low observed peak never authorizes lowering a bound by itself.
- A single DELTA or MEAN block with only the exact output space can still require the original scratch allowance. Insufficient space for a raw slice forces serial execution. Compacting batches can require repeated launches. Lag decode now copies bytes to reuse the dead link storage. Timing for all these costs is outstanding.
- Since caller output is used as temporary storage, any bytes outside the returned prefix must remain private. Production needs independent limits for the caller allocations and metadata. The separate aggregate admission helper cannot enforce process-wide RSS.
- The nine exposed repository losses of [Phase 4B](../phase4b/RESULTS.md) remain a compression problem. This arm only addresses scratch usage. No codec 18 or N4 compatibility follows.

## Rerun history

The first audit compile stopped on ambiguous parentheses in a test condition and was corrected. A first ThreadSanitizer invocation ended with a shell parsing warning after a concurrent edit to the runner. The complete sanitizer suites were repeated with the runner fixed and returned zero.

The initial O3 compatibility check preceded the final tighter estimate for isolated residuals. The O2 compatibility check after that change matched the same pinned rows. No failed compile or malformed wrapper output is counted as a successful check.
