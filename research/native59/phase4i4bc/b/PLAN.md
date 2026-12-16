# B · Modular translation coding (TC)

Exposed research control only. [Fixed recipes and hash seed](data.py)
precede generation. No fresh evaluation, natural corpus or stock planner
change. Position i uses the latest j<i preceded by the same pair of
mod-256 first differences. Their last-byte gap s supplies the translation.
Copy from j adding s to each byte, allowing sequential overlap. A literal
instead sends the XOR from that prediction (zero prediction on a cold key).
Both paths pay adaptive binary interval coding and a tag. TC1 takes the
longest copy of length 1 to 65535 when possible. TC0 removes copy events
while keeping the dictionary, prediction and literal contexts. See
[wire](WIRE.md) for the exact model. This is a comparison of two arms of
one mechanism. My hypothesis is that translation saves material on repeated
shifted shapes, even after metadata. A negative control is a repeated
two-difference context with unrelated successors. TC1 may spend more than
TC0 on single-byte hits. Long copies remove offset and literal decisions,
but deprive later literals of training.

Measure all twelve generated streams at 1536 and 16384 bytes. Sizes are
recuts and several streams deliberately share a base pattern. Neither
independence nor user traffic weighting is assumed. T1 with external raw
length, output allowance 2n+4096. Ten arms comprise 18 on M/R/R0, M KLZMA
8, HB1, E0, E1, J, TC0 and TC1. Positive lengths must restore exactly.
Charge min(body,raw), or raw on decline. Show positive lengths, declines,
common accepts, every adverse case and forced-body costs separately.
This diagnostic lacks archive selection and metadata and cannot qualify
a route. Independent Python inverse by F. No timings or speed inferences.

Cap 320 C encodes. 240 primitive observations, 48 further scalar TC checks,
16 tiny TC1 C observations against an exact independent Python writer, 16
short-cap TC1 refusals on those tiny words. Scalar parity on all panel TC
rows. Test lengths, tag, trailing bytes and other inverse failures. Tiny
enumeration includes all legal TC1 parses and pays actual tag and
termination, no restriction to greedy decisions. It measures regret inside
this grammar, separately from the 24 observations.

Fail universal adoption if any safety issue, charged aggregate loss against
any of M/R/R0 18, HB1 or M KLZMA, or any paid cell grows by at least 0.5%.
A single narrower next study would require both chord cuts to beat those
same controls after paying the tag. No automatic gate may be inferred from
one synthetic recipe. A failure on prior primary families is not repaired
by a diagnostic success.
