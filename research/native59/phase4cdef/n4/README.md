# Reviewed N4 fixture exchange

Check out `569061161275d4bf40fb8d5a78e2804c9eec4867` into `n4-base` beside the current sources in each existing producer and consumer job. Its N4 driver and codec sources match the reviewed `de576c84` tree. This is a separate snapshot from the earlier frozen guarded binary used for historical sizes.

From the current worktree, with `d=research/native59/phase4cdef`, run the producer once per platform.

```sh
sh "$d/n4/exchange.sh" produce "$GITHUB_WORKSPACE/n4-base" "$RUNNER_TEMP/fixtures/n4"
```

Include the complete `n4/` subdirectory in each platform artifact. Download artifacts into separate directories below `peers/`. Run this consumer on each platform.

```sh
sh "$d/n4/exchange.sh" consume "$GITHUB_WORKSPACE/n4-base" "$RUNNER_TEMP/peers"/*/n4
```

The wrapper requires the pinned source and one artifact each from Apple arm64, Linux arm64 and Linux x86-64. It compares every native and scalar fixture stream before the reads. The archive's own `check.sh` produces the fixtures. Its `exercise.c` regenerates and compares all seven frames on read, checks T1/2/4/8/10/16 re-encoding and exact restoration, and exercises 384 header bit changes per invocation. Each consumer's native build reads every scalar stream and its scalar build reads every native stream. No new codec or separate workflow is needed.

Local guarded checks covered shell syntax, wrong checkout and missing peer refusal, compilation of both pinned exchange drivers and the archive's serial `test.c --tiny` in both configurations. Each produced 175 trials and digest `b0f449b8`. The sandbox denied the requested lower priority. Checks ran serially outside timing windows. These checks leave the full hosted exchange and independent hardware qualification open.
