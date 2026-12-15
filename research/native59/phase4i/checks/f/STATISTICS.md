# Independent review design (unsigned, unrun)

The [programme plan](../../PLAN.md) fixes the primary byte estimand at
ordinary -9 T1. The entire archive size is the denominator for a paired
candidate-to-stock ratio. Evaluate against M and R separately, using one
locked candidate and the same family list. Keep R0 as a different control.
Report the sum of complete candidate sizes divided by the sum of complete
stock sizes, the mean of family ratios, the mean of category means and each
prespecified weighted mix. Weight related files **within** a family by
summing their archive bytes before taking its ratio. Mix tilts apply to the
category means. If conclusions change with weights, narrow the scope.
Use exact bytes and include all wrappers and charged fallbacks. No
confidence interval excuses a hard cell failure.

## Sampling unit and missingness

Use independently sourced families. Keep versions, derivatives, excerpts,
generated variants sharing a template, archives and their extracted members
in one cluster. A large collection can thus be one observation. Before
locking, determine whether any cluster spans categories and use one declared
primary category for that cluster. If this cannot be done, report both the
overlap and the smaller effective population. Preserve the same draws across
M and R. Repeated calls, workers, architectures, timing rounds and ablation
arms never create families.

Missing paired cells, preflight refusal without a paid fallback, missing
readers, unsupported features and corruption remain separate rows. Do not
credit zero or replace a missing family with another. A mandatory gap
precludes the full-scope verdict. A complete-case analysis, if requested,
must show excluded counts and bytes per arm alongside its narrowed scope.
Report the worst individual condition and file, every loss, new and inherited
level inversions, and per-route exposure separately.

## Precision and power

Three development and two transfer families per major category are a
screen. For independent planning, let one paired unit be a family-level
archive ratio with between-family SD s. For the ratio of sums, use the
linearized family residual (candidate bytes − target ratio × stock bytes)
divided by mean stock bytes. Its SD can be much larger. A planning
approximation for a one-sided test at alpha 0.0125 per baseline
(Bonferroni on a one-sided familywise 0.025) with 90% power **per test**
is ceiling(((2.2414 + 1.2816) × s / gap)²). The gap is the distance to
the target, for example 0.96 truth versus 0.98 gate. An effect at the
threshold has no margin to prove that threshold.

| Assumed paired SD | Independent families, gap 2 points | Equal allocation across 13 categories |
|---|---:|---:|
| 5 points | 78 | 6 × 13 = 78 |
| 10 points | 311 | 24 × 13 = 312 |

The independent campaign would need **all** of these as new families.
No development families count toward it. At 378 arm-phase invocations per
family per host/setting before replacements, the two equal allocations
alone cost 29,484 or 117,936 invocations at one level, cap and I/O path
per host, before additional qualification cells. This is neither a minimum
for each specialist nor an adequate design for all performance endpoints.
For a 1-point gap the unrounded requirement quadruples. For skewed
exposures report the diagnostic effective count (sum of weights)² /
sum of squared weights. Reconsider sample size before locking if one
family can dominate. An unsupported variance, too few independent families
or underpowered stratum leaves the conclusion open.

## Inference after separate owner authorization

On the sealed population, under the independent operator only, draw
10,000 bootstrap replicates of families with replacement within each
category using Python Random(43317) on sorted keys, preserving each
cluster in full. Record the Python version and implementation. Recompute
all paired estimands, including the full ratio of sums, on each draw.
Report 2.5th and 97.5th percentile bounds as descriptive 95% intervals
and the one-sided 98.75th percentile upper bound for the two prespecified
byte claims. Require both upper bounds ≤0.98 along with all other owner
gates for a positive primary byte finding. Repeated observations at
different hosts, teams or settings retain their own scorecards. For any
separately prespecified suite of specialist claims with adequate power,
apply Holm step-down testing within the locked suite, allocating its own
error budget before a new independent confirmation. Keep all unregistered
patterns exploratory.

Account for machine noise within each matched cell and phase. For valid
paired rounds, define the conservative log noise radius as the maximum
absolute log ratio between duplicate stocks. Compare the log of the median paired
candidate ratio against that radius symmetrically. Inside it score 1.00.
Publish the ordinary median paired ratio, raw differences, median absolute
deviation, duplicate-stock spread and all excluded rounds even when the
score is neutral. For an even count, use the ordinary median paired ratio
for the decision (take its log), avoiding a geometric middle-pair average.
Where a valid round is missing preserve the owner protocol, including the
minimum of five valid rounds. This conservative duplicate rule can hide
real losses under excessive noise. Do not qualify a cell with unresolved
measurement quality or a direction inconsistent with the precise physical
peak and latency gates. Test end-to-end latency directly. No tail,
throughput, memory, energy or independent measurement has been made here.
