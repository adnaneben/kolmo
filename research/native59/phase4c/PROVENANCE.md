# Code and data lineage

The shared research base is `78866c3dffe8de98220fe35a55bf26867d3a7978`.
Codex wrote the Phase 4C candidate code under Apache-2.0. The [candidate
manifest](candidates.csv) identifies the original source revisions and
SHA-256 values. The [benchmark manifest](benchmarks.csv) pins the evidence
files by content so they can be checked after integration.

| Component | Origin and dependencies | Comparison boundary |
|---|---|---|
| Inverse | Stable occurrences, prior Kolmo cyclic pair research and the B4 compact column contract. | B4 handles other sample layouts or larger blocks. The trial uses the project forward oracle to classify canonical small inputs. |
| Forward | Prefix refinement, shortest-period detection and exact expansion of equivalent suffixes. | Larger blocks delegate to B4. The tests switch to B4 as the order reference above 8,192 bytes. |
| Model | A PAQ/lpaq-family context mixer: hashed nibble pages with 16-bit check tags and count-pair node states, a match model with a predicted-byte streak, an 11-input logistic mixer with two selected weight rows and a carryless 32-bit binary arithmetic coder. Both link tables are generated locally. | The standalone model uses libc. The historical codec 18 implementation is linked separately for the panel comparator. |
| Forward sort lineage | Prefix doubling with skipped sorted runs is the Larsson–Sadakane (qsufsort) method. Period detection is the Knuth–Morris–Pratt prefix function. | See the [transform notes](transform/README.md). |

No third-party implementation or probability table was imported into the
4C candidates. The model's design lineage is the PAQ family by Matt
Mahoney and others, in particular lpaq1, which combine the same
elements. lpaq1 and paq8 are GPL. The 16 December review saw no copied
code and found at most 1.5% structural similarity to Kolmo's own qlfc,
range coder, mixer and predictor, but it did not compare model.c with
the lpaq1 or paq8 sources (review finding B155-6). Do that side by side
before any product use. The [transform notes](transform/README.md) and [model
notes](model/DESIGN.md) identify prior exposure and remaining review.
No clean-room certification or notice change is implied.

The first 18 panel cases match the recorded Phase 4B input lengths and
FNV fingerprints. The source archive comes from `src` at
`8e2d15029a09eebb9060f473a774c944774304c8`. Five more repository fixtures
and 15 prefixes are exposed development cases. The [panel rows](model/evidence/panel.csv)
record SHA-256 for inputs, emitted frames and restores. The [model build
record](model/evidence/provenance.log) identifies the compiler and tested
binaries. The transform records pin source and output tables only. Fresh
binary provenance is required for any independent timing.
