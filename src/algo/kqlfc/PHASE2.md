# KQLFC scalar candidate

This transform belongs to an isolated research stack. Its pair packets differ
from the first scalar checkpoint. Do not feed them to a decoder for that
checkpoint. No on-disk codec identifier or registry has changed.

## Rank update

The first symbol in the permutation is the most recent one. The remaining
255 entries are sorted by descending bit width of heat. When a new symbol
arrives, remove it from the tail and insert the previous leader at the
beginning of its band. A nine-entry cumulative count gives this insertion
point without scanning unrelated bands. Decay moves each boundary one band,
because halving a positive integer lowers its bit width by one. The encoder
uses a hot rank-1 test then a bounded byte search. A contiguous shift updates
the permutation. The decoder no longer maintains a redundant inverse array.

Model storage is 532 bytes (previously 772 on arm64). There is no dynamic
allocation. Budget the input and output separately and allow for compiler
stack-frame overhead. The encode limit remains n + floor(n/2), evaluated
with checked addition. The caller supplies the exact original decode length.
All model updates and packet decisions are integer-only.

## Pair-aware packets

Runs of exactly two raise a saturating score by one, and longer runs lower
it by one. The score is clamped to 0–6, starts at zero and selects pair mode
at 3 or above, using only past runs. A pair then saves a byte, while longer
runs can cost an additional byte. A rank after the initial symbol cannot be
zero, so an unambiguous extra zero signals a longer run. See kqlfc.c for the
byte grammar. This is an original experimental model with no imported data.

## Size screen

Compared with e34e898f using research/native59/combine.c at the same base,
with only KQLFC changed. Each entry is the total payload bytes across 20
synthetic sizes, excluding framing. The existing KRange backend is used.

| Family | KQLFC before | After | KLZP + KQLFC before | After |
| --- | ---: | ---: | ---: | ---: |
| Zeros | 142 | 142 | 192 | 192 |
| FF | 142 | 142 | 184 | 184 |
| Ramp | 4257 | 4257 | 3327 | 3330 |
| Four-symbol random | 131064 | 120350 | 145903 | 135385 |
| Random bytes | 467333 | 465680 | 505608 | 501303 |
| Repeated phrase | 506 | 505 | 453 | 449 |

The ramp with both transforms grew by three bytes. The four-symbol and
random inputs still favour skipping this stage against the bare pipeline.
The standalone 65,537-byte adjacent-pair sequence dropped from 98,305 to
65,540 transformed bytes before entropy coding. No timing verdict, broad
holdout gain or production qualification is implied. The comparison search
and permutation shifts still need controlled performance measurement.
